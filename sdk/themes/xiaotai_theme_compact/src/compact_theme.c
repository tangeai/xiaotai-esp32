// SPDX-License-Identifier: MIT
/* The theme itself: the layers, what is rebuilt and what only updated, the
 * toast, the controls for diagnostics. */
#include <string.h>
#include "compact.h"
#include "xiaotai/port/mem.h"
#include "xiaotai/theme_lcd_config.h"

/* The theme draws with the kit's 26 px face, so its manifest sets
 * THEME_LCD_LARGE_TEXT; the component's CMakeLists stops an ESP-IDF build
 * that is without it. */

LV_FONT_DECLARE(lcd_font_cn_26);
LV_FONT_DECLARE(ui_font_cn_18);
LV_FONT_DECLARE(lcd_icons_28);
LV_FONT_DECLARE(lcd_icons_20);
LV_FONT_DECLARE(lcd_font_num_48);
LV_FONT_DECLARE(lcd_font_num_64);
LV_FONT_DECLARE(lcd_font_num_96);
LV_FONT_DECLARE(lcd_font_num_160);

enum { DESIGN_WIDTH = 368, DESIGN_HEIGHT = 448 };

static int match(const xiaotai_display_desc_t *display)
{
    if (!display || display->pixel != XIAOTAI_PIXEL_RGB565 || (display->flags & XIAOTAI_DISPLAY_SLOW_REFRESH)) return 0;
    if (display->width < 300 || display->width > 480 || display->height < 300 || display->height > 480) return 0;
    return display->width <= display->height ? 90 : 0;
}

static xiaotai_err_t start(const xiaotai_ui_host_t *host, void **state)
{
    if (!state) return XIAOTAI_ERR_INVALID_ARG;
    *state = NULL;
    if (!host) return XIAOTAI_ERR_INVALID_ARG;
    const xiaotai_display_desc_t *desc = xiaotai_ui_host_display(host);
    lv_display_t *display = xiaotai_ui_host_root(host);
    if (!display || !match(desc)) return XIAOTAI_ERR_NOT_SUPPORTED;
    cp_state_t *s = xiaotai_mem_calloc(XIAOTAI_MEM_BULK, 1, sizeof(*s));
    if (!s) return XIAOTAI_ERR_NO_MEM;
    s->host = host;
    s->width = desc->width;
    s->height = desc->height;
    const int32_t across = s->width * 256 / DESIGN_WIDTH, down = s->height * 256 / DESIGN_HEIGHT;
    s->unit = across < down ? across : down;
    s->text = &lcd_font_cn_26;
    s->small = &ui_font_cn_18;
    s->icons = &lcd_icons_28;
    s->icons_small = &lcd_icons_20;
    s->digits = &lcd_font_num_48;
    s->digits_large = &lcd_font_num_64;
    s->digits_huge = &lcd_font_num_96;
    s->digits_giant = &lcd_font_num_160;
    cp_styles_init(s);
    /* A touch screen is operated where it is touched: no key focus to show. */
    if (desc->touch) {
        lv_style_reset(&s->st.focus);
        lv_style_init(&s->st.focus);
    }
    s->root = cp_obj(lv_display_get_screen_active(display), NULL);
    lv_obj_set_size(s->root, s->width, s->height);
    lv_obj_set_style_bg_color(s->root, lv_color_hex(CP_BLACK), 0);
    lv_obj_set_style_bg_opa(s->root, LV_OPA_COVER, 0);
    lv_obj_set_style_text_font(s->root, s->text, 0);
    lv_obj_set_style_text_color(s->root, lv_color_hex(CP_TEXT), 0);
    /* Without one, or when hers fails to start (her pictures are not for this
     * display), the orb. */
    const xiaotai_theme_lcd_actor_t *actor = xiaotai_theme_lcd_actor_select(desc);
    if (actor && actor->start(host, &s->actor_state) == XIAOTAI_OK) s->actor = actor;
    *state = s;
    return XIAOTAI_OK;
}

/* ------------------------------------------------------------------ input */

static void overlay_background(lv_event_t *event)
{
    const cp_state_t *s = lv_event_get_user_data(event);
    const cp_layer_t *l = s->layer[XIAOTAI_LAYER_OVERLAY];
    if (!l || lv_event_get_target_obj(event) != l->root) return;
    xiaotai_ui_input_t input;
    switch (lv_event_get_code(event)) {
    case LV_EVENT_PRESSED: input = XIAOTAI_UI_INPUT_PRESS; break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST: input = XIAOTAI_UI_INPUT_RELEASE; break;
    case LV_EVENT_CLICKED: input = XIAOTAI_UI_INPUT_TAP; break;
    default: return;
    }
    xiaotai_ui_host_input(s->host, XIAOTAI_LAYER_OVERLAY, XIAOTAI_UI_ELEMENT_OTHER, 0, input, 0, NULL);
}

static void gesture(lv_event_t *event)
{
    const cp_state_t *s = lv_event_get_user_data(event);
    lv_indev_t *indev = lv_indev_active();
    if (!indev) return;
    /* What a finger drags along keeps the drag: a slider. */
    lv_obj_t *const touched = lv_indev_get_active_obj();
    if (touched && lv_obj_is_editable(touched)) return;
    xiaotai_ui_input_t input;
    switch (lv_indev_get_gesture_dir(indev)) {
    case LV_DIR_LEFT: input = XIAOTAI_UI_INPUT_SWIPE_LEFT; break;
    case LV_DIR_RIGHT: input = XIAOTAI_UI_INPUT_SWIPE_RIGHT; break;
    case LV_DIR_TOP: input = XIAOTAI_UI_INPUT_SWIPE_UP; break;
    case LV_DIR_BOTTOM: input = XIAOTAI_UI_INPUT_SWIPE_DOWN; break;
    default: return;
    }
    const cp_layer_t *overlay = s->layer[XIAOTAI_LAYER_OVERLAY];
    const uint8_t layer = overlay && lv_event_get_current_target_obj(event) == overlay->root ?
                          XIAOTAI_LAYER_OVERLAY : XIAOTAI_LAYER_PAGE;
    xiaotai_ui_host_input(s->host, layer, XIAOTAI_UI_ELEMENT_OTHER, 0, input, 0, NULL);
}

/* ----------------------------------------------------------------- layers */

static void layer_clear(cp_state_t *s, uint8_t index)
{
    cp_layer_t *l = s->layer[index];
    if (!l) return;
    if (l->custom && l->custom->close) l->custom->close(l->custom_state);
    cp_code_drop(l);
    /* The actor lets go of her widget before it is deleted with the page. */
    if (l->figure && s->actor) s->actor->detach(s->actor_state);
    /* Controls still held send their release while they are deleted. */
    if (l->root) lv_obj_delete(l->root);
    cp_form_free(l);
    for (size_t i = 0; i < l->item_count; ++i) cp_ctl_free(&l->item[i]);
    xiaotai_mem_free(l->item);
    for (size_t i = 0; i < XIAOTAI_VIEW_ACTIONS_MAX; ++i) cp_ctl_free(&l->action[i]);
    for (size_t i = 0; i < XIAOTAI_VIEW_INDICATORS_MAX; ++i) cp_ctl_free(&l->indicator[i]);
    xiaotai_mem_free(l);
    s->layer[index] = NULL;
}

static cp_layer_t *layer_new(cp_state_t *s, uint8_t index)
{
    cp_layer_t *l = xiaotai_mem_calloc(XIAOTAI_MEM_BULK, 1, sizeof(*l));
    if (!l) return NULL;
    l->s = s;
    l->index = index;
    l->spin = -1;
    for (size_t i = 0; i < XIAOTAI_VIEW_ACTIONS_MAX; ++i) l->action[i].tone = -1;
    for (size_t i = 0; i < XIAOTAI_VIEW_INDICATORS_MAX; ++i) l->indicator[i].tone = -1;
    s->layer[index] = l;
    return l;
}

static void layer_build(cp_state_t *s, cp_layer_t *l, const xiaotai_ui_layer_t *layer)
{
    const xiaotai_view_t *v = &layer->view;
    l->shape = cp_shape(v, l->index);
    l->root = cp_obj(s->root, NULL);
    lv_obj_set_size(l->root, s->width, s->height);
    /* A swipe anywhere on the layer ends here, also one that starts where
     * there is nothing to press, instead of going on to the screen. */
    lv_obj_add_flag(l->root, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(l->root, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(l->root, gesture, LV_EVENT_GESTURE, s);
    if (v->kind == XIAOTAI_VIEW_CUSTOM) {
        l->custom = xiaotai_ui_template_find(s->host, v->custom);
        if (l->custom) {
            l->canvas = (xiaotai_ui_canvas_t){.backend = XIAOTAI_UI_BACKEND_LVGL, .root = l->root,
                .width = (uint16_t)s->width, .height = (uint16_t)s->height};
            if (l->custom->open(s->host, &l->canvas, layer, &l->custom_state) == XIAOTAI_OK) {
                l->built = CP_BUILT_TEMPLATE;
                return;
            }
            lv_obj_clean(l->root);
            l->custom = NULL;
            l->custom_state = NULL;
        }
    }
    if (l->index == XIAOTAI_LAYER_OVERLAY) {
        /* The page dims; a tap beside the card is the overlay's own input. */
        lv_obj_set_style_bg_color(l->root, lv_color_hex(CP_BLACK), 0);
        lv_obj_set_style_bg_opa(l->root, LV_OPA_70, 0);
        lv_obj_add_event_cb(l->root, overlay_background, LV_EVENT_ALL, s);
    }
    cp_build(l, layer);
}

/* The same page shown again (the same kind, id and arrangement) keeps its
 * widgets and where its list was scrolled to; anything else is built anew. */
static bool reusable(const cp_layer_t *l, const xiaotai_view_t *v)
{
    if (l->built == CP_BUILT_TEMPLATE || v->kind == XIAOTAI_VIEW_CUSTOM || l->shape != cp_shape(v, l->index))
        return false;
    const char *id = v->id ? v->id : "";
    return strlen(id) < sizeof(l->id) && !strcmp(l->id, id);
}

static void render_layer(cp_state_t *s, const xiaotai_ui_layer_t *layer, const xiaotai_ui_scene_t *scene, uint8_t index)
{
    cp_layer_t *l = s->layer[index];
    if (!layer->present) {
        layer_clear(s, index);
        return;
    }
    const xiaotai_view_t *v = &layer->view;
    /* A new view that cannot keep the widgets, or the same view now laid out
     * otherwise (the assistant started talking, an action came or went). */
    const bool fresh = !l || ((layer->changed & XIAOTAI_CHANGED_IDENTITY) ? !reusable(l, v) :
                              !l->custom && l->shape != cp_shape(v, index));
    if (fresh) {
        layer_clear(s, index);
        l = layer_new(s, index);
        if (!l) return;
        const char *id = v->id ? v->id : "";
        const size_t n = strlen(id);
        if (n < sizeof(l->id)) memcpy(l->id, id, n + 1U);
        if (index == XIAOTAI_LAYER_PAGE) s->template_toast = false;
        /* A new page sets hundreds of styles. Each would lay its labels out
         * and mark the screen again; once at the end does for all of them. A
         * template may measure what it builds, so it goes on as usual. */
        lv_obj_enable_style_refresh(v->kind == XIAOTAI_VIEW_CUSTOM);
        layer_build(s, l, layer);
    }
    xiaotai_ui_layer_t all;
    if (layer->changed & XIAOTAI_CHANGED_IDENTITY || fresh) {
        /* Built or kept: everything is new to it. Where the focus is gets
         * drawn with the rows; only a focus the keys move scrolls, so a
         * page opens at its top. */
        all = *layer;
        all.changed = ~(uint32_t)XIAOTAI_CHANGED_FOCUS;
        layer = &all;
    }
    if (layer->changed || scene->clock_changed || cp_form_dirty(l)) {
        if (l->custom) l->custom->update(l->custom_state, &l->canvas, layer, scene);
        else cp_update(l, layer, scene);
    }
    if (!fresh) return;
    lv_obj_enable_style_refresh(true);
    lv_obj_refresh_style(l->root, LV_PART_ANY, LV_STYLE_PROP_ANY);
}

static void render_toast(cp_state_t *s, const xiaotai_ui_layer_t *t)
{
    const cp_layer_t *page = s->layer[XIAOTAI_LAYER_PAGE];
    if (page && page->custom && page->custom->toast && (t->present || s->template_toast)) {
        if (page->custom->toast(page->custom_state, t->present ? t->view.text : NULL)) {
            s->template_toast = t->present;
            layer_clear(s, XIAOTAI_LAYER_TOAST);
            return;
        }
    }
    s->template_toast = false;
    if (!t->present) {
        layer_clear(s, XIAOTAI_LAYER_TOAST);
        return;
    }
    cp_layer_t *l = s->layer[XIAOTAI_LAYER_TOAST];
    const bool fresh = !l;
    if (fresh) {
        l = layer_new(s, XIAOTAI_LAYER_TOAST);
        if (!l) return;
        /* A pill over the status line: the line it covers is the page's
         * name, which the reader already knows. */
        l->root = cp_obj(s->root, &s->st.toast);
        l->text = cp_label(l->root, NULL);
        lv_label_set_long_mode(l->text, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_align(l->text, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_line_space(l->text, cp_px(s, 2), 0);
    }
    if (!fresh && !t->changed) return;
    const char *text = t->view.text ? t->view.text : "";
    const int32_t pad_x = cp_px(s, 22), pad_y = cp_px(s, 12), space = cp_px(s, 2);
    const int32_t widest = s->width - 2 * cp_px(s, 28) - 2 * pad_x;
    lv_point_t size;
    lv_text_get_size(&size, text, s->small, 0, space, widest, LV_TEXT_FLAG_NONE);
    /* Up to three lines; a longer notice ends in dots. */
    const int32_t line = lv_font_get_line_height(s->small);
    const int32_t rows = size.y > 3 * line + 2 * space ? 3 * line + 2 * space : size.y;
    lv_label_set_long_mode(l->text, size.y > rows ? LV_LABEL_LONG_DOT : LV_LABEL_LONG_WRAP);
    lv_obj_set_size(l->text, size.x + 1, rows);
    cp_text(l->text, text);
    const int32_t minimum = cp_px(s, 140);
    const int32_t width = size.x + 1 + 2 * pad_x < minimum ? minimum : size.x + 1 + 2 * pad_x;
    lv_obj_set_size(l->root, width, rows + 2 * pad_y);
    lv_obj_align(l->root, LV_ALIGN_TOP_MID, 0, cp_px(s, 12));
    lv_obj_center(l->text);
}

static void render(void *state, const xiaotai_ui_scene_t *scene)
{
    cp_state_t *s = state;
    if (!s || !scene) return;
    render_layer(s, &scene->page, scene, XIAOTAI_LAYER_PAGE);
    render_layer(s, &scene->overlay, scene, XIAOTAI_LAYER_OVERLAY);
    render_toast(s, &scene->toast);
    if (s->layer[XIAOTAI_LAYER_PAGE]) lv_obj_move_to_index(s->layer[XIAOTAI_LAYER_PAGE]->root, 0);
    if (s->layer[XIAOTAI_LAYER_TOAST]) lv_obj_move_foreground(s->layer[XIAOTAI_LAYER_TOAST]->root);
}

static uint32_t tick(void *state, uint32_t now_ms)
{
    cp_state_t *s = state;
    if (!s) return 0;
    cp_layer_t *top = s->layer[XIAOTAI_LAYER_OVERLAY] ? s->layer[XIAOTAI_LAYER_OVERLAY] : s->layer[XIAOTAI_LAYER_PAGE];
    uint32_t next = top && !top->custom ? cp_pages_tick(top, now_ms) : 0;
    /* A caption turns its pages under a dialog too. */
    for (uint8_t i = XIAOTAI_LAYER_PAGE; i <= XIAOTAI_LAYER_OVERLAY; ++i) {
        cp_layer_t *l = s->layer[i];
        const uint32_t words = l && !l->custom ? xiaotai_theme_lcd_caption_tick(&l->caption, l->text, now_ms) : 0;
        if (words && (!next || words < next)) next = words;
    }
    if (s->actor) {
        /* She keeps her time off the page too; a dialog over the page hides her. */
        cp_layer_t *page = s->layer[XIAOTAI_LAYER_PAGE];
        lv_obj_t *figure = page ? page->figure : NULL;
        const bool shown = figure && !s->asleep && !s->layer[XIAOTAI_LAYER_OVERLAY];
        const uint32_t her = s->actor->tick(s->actor_state, now_ms, shown);
        cp_show(figure, shown);
        if (shown && her && (!next || her < next)) next = her;
    }
    return next;
}

static void sleep_(void *state, bool asleep)
{
    cp_state_t *s = state;
    if (!s) return;
    s->asleep = asleep;
    if (s->actor && s->actor->sleep) s->actor->sleep(s->actor_state, asleep);
}

static void report(void *state, char *line, size_t capacity)
{
    const cp_state_t *s = state;
    if (line && capacity) line[0] = '\0';
    if (s && s->actor && s->actor->report) s->actor->report(s->actor_state, line, capacity);
}

static size_t controls(void *state, xiaotai_ui_control_t *out, size_t capacity)
{
    cp_state_t *s = state;
    if (!s) return 0;
    if (!out) capacity = 0;
    lv_obj_update_layout(s->root);
    size_t count = 0;
#define SLOT (count < capacity ? out + count : NULL)
#define ROOM (count < capacity ? capacity - count : 0)
    for (int i = XIAOTAI_LAYER_OVERLAY; i >= XIAOTAI_LAYER_PAGE; --i) {
        cp_layer_t *l = s->layer[i];
        if (!l) continue;
        if (l->custom) {
            if (l->custom->controls) count += l->custom->controls(l->custom_state, SLOT, ROOM);
            continue;
        }
        if (l->form) count += cp_form_controls(l, SLOT, ROOM);
        for (size_t j = 0; j < l->item_count; ++j)
            if (cp_measure(&l->item[j], (uint8_t)i, SLOT)) ++count;
        for (size_t j = 0; j < XIAOTAI_VIEW_ACTIONS_MAX; ++j)
            if (cp_measure(&l->action[j], (uint8_t)i, SLOT)) ++count;
        for (size_t j = 0; j < XIAOTAI_VIEW_INDICATORS_MAX; ++j)
            if (cp_measure(&l->indicator[j], (uint8_t)i, SLOT)) ++count;
    }
#undef SLOT
#undef ROOM
    return count;
}

static void stop(void *state)
{
    cp_state_t *s = state;
    if (!s) return;
    for (uint8_t i = 0; i < 3; ++i) layer_clear(s, i);
    if (s->actor) s->actor->stop(s->actor_state);
    lv_obj_delete(s->root);
    cp_styles_reset(s);
    xiaotai_mem_free(s);
}

const xiaotai_theme_t xiaotai_theme_compact = {
    .name = XIAOTAI_THEME_COMPACT_NAME, .backend = XIAOTAI_UI_BACKEND_LVGL, .match = match, .start = start,
    .render = render, .tick = tick, .sleep = sleep_, .controls = controls, .report = report, .stop = stop,
    .stack_bytes = XIAOTAI_THEME_COMPACT_STACK_BYTES, .clock_on_home = true,
};

xiaotai_err_t xiaotai_engine_theme_compact_init(void)
{
    return xiaotai_ui_theme_register(&xiaotai_theme_compact);
}
