// SPDX-License-Identifier: MIT
#include <stdio.h>
#include <string.h>
#include "compact.h"
#include "src/display/lv_display_private.h"
#include "src/misc/lv_area_private.h"
#include "xiaotai/port/mem.h"
#include "../../xiaotai_theme_lcd_kit/assets/lcd_icons.h"
#if LV_USE_QRCODE
#include "src/libs/qrcode/qrcodegen.h"
#endif

/* ----------------------------------------------------------------- styles */

static void tone_style(lv_style_t *up, lv_style_t *down, uint32_t fill, uint32_t pressed, uint32_t ink, bool quiet)
{
    lv_style_init(up);
    lv_style_set_bg_color(up, lv_color_hex(fill));
    lv_style_set_bg_opa(up, quiet ? LV_OPA_TRANSP : LV_OPA_COVER);
    lv_style_set_text_color(up, lv_color_hex(ink));
    lv_style_init(down);
    lv_style_set_bg_color(down, lv_color_hex(pressed));
    lv_style_set_bg_opa(down, LV_OPA_COVER);
}

/* Every widget takes its look from these, set up once: a style an object
 * shares costs it one entry, a style of its own a block per object. */
void cp_styles_init(cp_state_t *s)
{
    const int32_t margin = cp_px(s, 14), gap = cp_px(s, 8);
    lv_style_t *st;

    st = &s->st.box;
    lv_style_init(st);
    lv_style_set_width(st, lv_pct(100));
    lv_style_set_height(st, lv_pct(100));
    lv_style_set_layout(st, LV_LAYOUT_FLEX);
    lv_style_set_flex_flow(st, LV_FLEX_FLOW_COLUMN);

    st = &s->st.header;
    lv_style_init(st);
    lv_style_set_width(st, lv_pct(100));
    lv_style_set_height(st, cp_px(s, 80));
    lv_style_set_layout(st, LV_LAYOUT_FLEX);
    lv_style_set_flex_flow(st, LV_FLEX_FLOW_ROW);
    lv_style_set_flex_cross_place(st, LV_FLEX_ALIGN_CENTER);
    lv_style_set_flex_track_place(st, LV_FLEX_ALIGN_CENTER);
    lv_style_set_pad_left(st, margin);
    lv_style_set_pad_right(st, margin);
    lv_style_set_pad_column(st, cp_px(s, 12));

    st = &s->st.body;
    lv_style_init(st);
    lv_style_set_width(st, lv_pct(100));
    lv_style_set_flex_grow(st, 1);
    lv_style_set_layout(st, LV_LAYOUT_FLEX);
    lv_style_set_flex_flow(st, LV_FLEX_FLOW_COLUMN);
    lv_style_set_pad_left(st, margin);
    lv_style_set_pad_right(st, margin);
    lv_style_set_pad_bottom(st, margin);
    lv_style_set_pad_row(st, gap);

    st = &s->st.footer;
    lv_style_init(st);
    lv_style_set_width(st, lv_pct(100));
    lv_style_set_height(st, LV_SIZE_CONTENT);
    lv_style_set_layout(st, LV_LAYOUT_FLEX);
    lv_style_set_flex_flow(st, LV_FLEX_FLOW_ROW_WRAP);
    lv_style_set_pad_left(st, margin);
    lv_style_set_pad_right(st, margin);
    lv_style_set_pad_bottom(st, margin);
    lv_style_set_pad_top(st, cp_px(s, 6));
    lv_style_set_pad_row(st, gap);
    lv_style_set_pad_column(st, gap);

    st = &s->st.card;
    lv_style_init(st);
    lv_style_set_width(st, lv_pct(100));
    lv_style_set_height(st, LV_SIZE_CONTENT);
    lv_style_set_bg_color(st, lv_color_hex(CP_CARD));
    lv_style_set_bg_opa(st, LV_OPA_COVER);
    lv_style_set_radius(st, cp_px(s, 24));
    lv_style_set_pad_all(st, cp_px(s, 16));
    lv_style_set_layout(st, LV_LAYOUT_FLEX);
    lv_style_set_flex_flow(st, LV_FLEX_FLOW_COLUMN);
    lv_style_set_pad_row(st, cp_px(s, 6));

    st = &s->st.row;
    lv_style_init(st);
    lv_style_set_width(st, lv_pct(100));
    lv_style_set_height(st, cp_px(s, 84));
    lv_style_set_bg_color(st, lv_color_hex(CP_CARD));
    lv_style_set_bg_opa(st, LV_OPA_COVER);
    lv_style_set_radius(st, cp_px(s, 24));

    st = &s->st.row_tall;
    lv_style_init(st);
    lv_style_set_height(st, cp_px(s, 104));

    st = &s->st.tile;
    lv_style_init(st);
    lv_style_set_width(st, (s->width - 2 * margin - gap) / 2);
    lv_style_set_height(st, cp_px(s, 120));
    lv_style_set_bg_color(st, lv_color_hex(CP_CARD));
    lv_style_set_bg_opa(st, LV_OPA_COVER);
    lv_style_set_radius(st, cp_px(s, 24));

    st = &s->st.row_on;
    lv_style_init(st);
    lv_style_set_border_color(st, lv_color_hex(CP_ACCENT));
    lv_style_set_border_width(st, cp_px(s, 2));

    st = &s->st.pressed;
    lv_style_init(st);
    lv_style_set_bg_color(st, lv_color_hex(CP_PRESSED));
    lv_style_set_bg_opa(st, LV_OPA_COVER);

    st = &s->st.disabled;
    lv_style_init(st);
    lv_style_set_bg_color(st, lv_color_hex(CP_CARD));
    lv_style_set_text_color(st, lv_color_hex(CP_FAINT));

    st = &s->st.button;
    lv_style_init(st);
    lv_style_set_height(st, cp_px(s, 72));
    lv_style_set_min_width(st, cp_px(s, 100));
    lv_style_set_flex_grow(st, 1);
    lv_style_set_radius(st, cp_px(s, 36));
    lv_style_set_pad_left(st, cp_px(s, 12));
    lv_style_set_pad_right(st, cp_px(s, 12));
    lv_style_set_layout(st, LV_LAYOUT_FLEX);
    lv_style_set_flex_flow(st, LV_FLEX_FLOW_ROW);
    lv_style_set_flex_main_place(st, LV_FLEX_ALIGN_CENTER);
    lv_style_set_flex_cross_place(st, LV_FLEX_ALIGN_CENTER);
    lv_style_set_flex_track_place(st, LV_FLEX_ALIGN_CENTER);
    lv_style_set_pad_column(st, cp_px(s, 8));
    lv_style_set_text_font(st, s->text);

    tone_style(&s->st.tone[CP_TONE_NEUTRAL], &s->st.tone_down[CP_TONE_NEUTRAL], CP_CARD_HIGH, CP_PRESSED, CP_TEXT, false);
    tone_style(&s->st.tone[CP_TONE_ACCENT], &s->st.tone_down[CP_TONE_ACCENT], CP_ACCENT, 0x48a8d0, CP_ACCENT_INK, false);
    tone_style(&s->st.tone[CP_TONE_POSITIVE], &s->st.tone_down[CP_TONE_POSITIVE], CP_POSITIVE, 0x28a848, CP_TEXT, false);
    tone_style(&s->st.tone[CP_TONE_DESTRUCTIVE], &s->st.tone_down[CP_TONE_DESTRUCTIVE], CP_DESTRUCTIVE, 0xc03828, CP_TEXT,
               false);
    tone_style(&s->st.tone[CP_TONE_QUIET], &s->st.tone_down[CP_TONE_QUIET], CP_CARD_HIGH, CP_CARD_HIGH, CP_ACCENT, true);

    st = &s->st.badge;
    lv_style_init(st);
    lv_style_set_radius(st, LV_RADIUS_CIRCLE);

    st = &s->st.round;
    lv_style_init(st);
    lv_style_set_width(st, LV_SIZE_CONTENT);
    lv_style_set_height(st, LV_SIZE_CONTENT);
    lv_style_set_layout(st, LV_LAYOUT_FLEX);
    lv_style_set_flex_flow(st, LV_FLEX_FLOW_COLUMN);
    lv_style_set_flex_cross_place(st, LV_FLEX_ALIGN_CENTER);
    lv_style_set_flex_track_place(st, LV_FLEX_ALIGN_CENTER);
    lv_style_set_pad_row(st, cp_px(s, 8));
    lv_style_set_text_font(st, s->small);
    lv_style_set_text_color(st, lv_color_hex(CP_TEXT));

    st = &s->st.title;
    lv_style_init(st);
    lv_style_set_text_font(st, s->text);
    lv_style_set_text_color(st, lv_color_hex(CP_TEXT));

    st = &s->st.muted;
    lv_style_init(st);
    lv_style_set_text_font(st, s->small);
    lv_style_set_text_color(st, lv_color_hex(CP_MUTED));

    st = &s->st.icon;
    lv_style_init(st);
    lv_style_set_text_font(st, s->icons);

    st = &s->st.icon_small;
    lv_style_init(st);
    lv_style_set_text_font(st, s->icons_small);

    st = &s->st.scrollbar;
    lv_style_init(st);
    lv_style_set_bg_color(st, lv_color_hex(CP_FAINT));
    lv_style_set_bg_opa(st, LV_OPA_70);
    lv_style_set_width(st, cp_px(s, 4));
    lv_style_set_radius(st, LV_RADIUS_CIRCLE);
    lv_style_set_pad_right(st, cp_px(s, 3));
    lv_style_set_pad_top(st, cp_px(s, 12));
    lv_style_set_pad_bottom(st, cp_px(s, 12));

    st = &s->st.focus;
    lv_style_init(st);
    lv_style_set_outline_color(st, lv_color_hex(CP_ACCENT));
    lv_style_set_outline_width(st, cp_px(s, 3));
    lv_style_set_outline_pad(st, cp_px(s, 2));

    st = &s->st.sheet;
    lv_style_init(st);
    lv_style_set_width(st, s->width - cp_px(s, 20));
    lv_style_set_height(st, LV_SIZE_CONTENT);
    lv_style_set_max_height(st, s->height - cp_px(s, 20));
    lv_style_set_bg_color(st, lv_color_hex(CP_CARD));
    lv_style_set_bg_opa(st, LV_OPA_COVER);
    lv_style_set_border_color(st, lv_color_hex(CP_LINE));
    lv_style_set_border_width(st, 1);
    lv_style_set_radius(st, cp_px(s, 32));
    lv_style_set_pad_top(st, cp_px(s, 8));
    lv_style_set_layout(st, LV_LAYOUT_FLEX);
    lv_style_set_flex_flow(st, LV_FLEX_FLOW_COLUMN);

    st = &s->st.toast;
    lv_style_init(st);
    lv_style_set_bg_color(st, lv_color_hex(CP_CARD_HIGH));
    lv_style_set_bg_opa(st, LV_OPA_COVER);
    lv_style_set_border_color(st, lv_color_hex(CP_LINE));
    lv_style_set_border_width(st, 1);
    lv_style_set_radius(st, cp_px(s, 26));
    lv_style_set_pad_left(st, cp_px(s, 20));
    lv_style_set_pad_right(st, cp_px(s, 20));
    lv_style_set_pad_top(st, cp_px(s, 12));
    lv_style_set_pad_bottom(st, cp_px(s, 12));
    lv_style_set_text_font(st, s->small);
    lv_style_set_text_color(st, lv_color_hex(CP_TEXT));
    lv_style_set_text_align(st, LV_TEXT_ALIGN_CENTER);

    st = &s->st.track;
    lv_style_init(st);
    lv_style_set_bg_color(st, lv_color_hex(CP_PRESSED));
    lv_style_set_bg_opa(st, LV_OPA_COVER);
    lv_style_set_radius(st, LV_RADIUS_CIRCLE);

    st = &s->st.indicator;
    lv_style_init(st);
    lv_style_set_bg_color(st, lv_color_hex(CP_ACCENT));
    lv_style_set_bg_opa(st, LV_OPA_COVER);
    lv_style_set_radius(st, LV_RADIUS_CIRCLE);

    st = &s->st.knob;
    lv_style_init(st);
    lv_style_set_bg_color(st, lv_color_hex(CP_TEXT));
    lv_style_set_bg_opa(st, LV_OPA_COVER);
    lv_style_set_radius(st, LV_RADIUS_CIRCLE);
    lv_style_set_pad_all(st, cp_px(s, 9));

    st = &s->st.chip;
    lv_style_init(st);
    lv_style_set_bg_color(st, lv_color_hex(CP_CARD_HIGH));
    lv_style_set_bg_opa(st, LV_OPA_COVER);
    lv_style_set_radius(st, cp_px(s, 24));
    lv_style_set_height(st, cp_px(s, 56));
    lv_style_set_width(st, LV_SIZE_CONTENT);
    lv_style_set_min_width(st, cp_px(s, 84));
    lv_style_set_pad_left(st, cp_px(s, 18));
    lv_style_set_pad_right(st, cp_px(s, 18));
    lv_style_set_text_font(st, s->text);
    lv_style_set_text_color(st, lv_color_hex(CP_TEXT));
    lv_style_set_layout(st, LV_LAYOUT_FLEX);
    lv_style_set_flex_main_place(st, LV_FLEX_ALIGN_CENTER);
    lv_style_set_flex_cross_place(st, LV_FLEX_ALIGN_CENTER);
    lv_style_set_flex_track_place(st, LV_FLEX_ALIGN_CENTER);

    st = &s->st.chip_on;
    lv_style_init(st);
    lv_style_set_bg_color(st, lv_color_hex(CP_ACCENT));
    lv_style_set_text_color(st, lv_color_hex(CP_ACCENT_INK));

    st = &s->st.key;
    lv_style_init(st);
    lv_style_set_bg_color(st, lv_color_hex(CP_CARD_HIGH));
    lv_style_set_bg_opa(st, LV_OPA_COVER);
    lv_style_set_radius(st, cp_px(s, 20));
    lv_style_set_text_font(st, s->text);
    lv_style_set_text_color(st, lv_color_hex(CP_TEXT));
    lv_style_set_width(st, (s->width - 2 * margin - 2 * gap) / 3);
}

void cp_styles_reset(cp_state_t *s)
{
    lv_style_t *first = (lv_style_t *)&s->st;
    for (size_t i = 0; i < sizeof(s->st) / sizeof(lv_style_t); ++i) lv_style_reset(first + i);
}

/* ---------------------------------------------------------------- widgets */

/* A page is built of dozens of these while somebody waits for it: the
 * toolkit's own theme is kept out, so an object starts with nothing set. */
static lv_obj_t *bare(lv_obj_t *parent, lv_obj_t *(*create)(lv_obj_t *))
{
    lv_display_t *const display = lv_obj_get_display(parent);
    lv_theme_t *const theme = display->theme;
    display->theme = NULL;
    lv_obj_t *obj = create(parent);
    display->theme = theme;
    return obj;
}

lv_obj_t *cp_obj(lv_obj_t *parent, const lv_style_t *style)
{
    lv_obj_t *obj = bare(parent, lv_obj_create);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICK_FOCUSABLE);
    if (style) lv_obj_add_style(obj, (lv_style_t *)style, 0);
    return obj;
}

lv_obj_t *cp_label(lv_obj_t *parent, const lv_style_t *style)
{
    lv_obj_t *obj = bare(parent, lv_label_create);
    lv_label_set_text_static(obj, "");   /* LVGL starts a label as "Text" */
    if (style) lv_obj_add_style(obj, (lv_style_t *)style, 0);
    return obj;
}

lv_obj_t *cp_image(lv_obj_t *parent)
{
    lv_obj_t *obj = bare(parent, lv_image_create);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

lv_obj_t *cp_arc(lv_obj_t *parent)
{
    lv_obj_t *obj = bare(parent, lv_arc_create);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

lv_obj_t *cp_slider(lv_obj_t *parent)
{
    lv_obj_t *obj = bare(parent, lv_slider_create);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_SCROLL_CHAIN);
    return obj;
}

bool cp_some(const char *text) { return text && text[0]; }

void cp_text(lv_obj_t *label, const char *text)
{
    if (!label) return;
    if (!text) text = "";
    if (strcmp(lv_label_get_text(label), text)) lv_label_set_text(label, text);
}

void cp_show(lv_obj_t *obj, bool visible)
{
    if (!obj || visible == !lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN)) return;
    if (visible) lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

void cp_enable(lv_obj_t *obj, bool enabled)
{
    if (!obj) return;
    lv_obj_set_state(obj, LV_STATE_DISABLED, !enabled);
    if (enabled) lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    else lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
}

const char *cp_icon(const char *name)
{
    static const struct { const char *name, *glyph; } icons[] = {
        {XIAOTAI_ICON_BACK, LCD_ICON_BACK}, {XIAOTAI_ICON_PREVIOUS, LCD_ICON_BACK},
        {XIAOTAI_ICON_NEXT, LCD_ICON_NEXT}, {XIAOTAI_ICON_MENU, LCD_ICON_MORE},
        {XIAOTAI_ICON_PHONE, LCD_ICON_PHONE}, {XIAOTAI_ICON_ACCEPT, LCD_ICON_CHECK},
        {XIAOTAI_ICON_HANGUP, LCD_ICON_HANGUP}, {XIAOTAI_ICON_STOP, LCD_ICON_STOP},
        {XIAOTAI_ICON_WIFI, LCD_ICON_WIFI}, {XIAOTAI_ICON_VOLUME, LCD_ICON_VOLUME},
        {XIAOTAI_ICON_MIC, LCD_ICON_MIC}, {XIAOTAI_ICON_MIC_OFF, LCD_ICON_MIC_OFF},
        {XIAOTAI_ICON_CAMERA, LCD_ICON_VIDEO}, {XIAOTAI_ICON_CAMERA_OFF, LCD_ICON_VIDEO_OFF},
        {XIAOTAI_ICON_SETTINGS, LCD_ICON_SETTINGS}, {XIAOTAI_ICON_REFRESH, LCD_ICON_REFRESH},
        {XIAOTAI_ICON_VIDEO, LCD_ICON_VIDEO}, {XIAOTAI_ICON_LOCK, LCD_ICON_LOCK},
        {XIAOTAI_ICON_CONTACTS, LCD_ICON_USER}, {XIAOTAI_ICON_GROUP, LCD_ICON_USERS},
        {XIAOTAI_ICON_FACE, LCD_ICON_SMILE}, {XIAOTAI_ICON_SOUND, LCD_ICON_SOUND},
        {XIAOTAI_ICON_PULSE, LCD_ICON_PULSE}, {XIAOTAI_ICON_ALARM, LCD_ICON_BELL},
        {XIAOTAI_ICON_TIMER, LCD_ICON_TIMER}, {XIAOTAI_ICON_CLOCK, LCD_ICON_CLOCK},
        {XIAOTAI_ICON_DOOR, LCD_ICON_DOOR}, {XIAOTAI_ICON_KEY, LCD_ICON_KEY},
        {XIAOTAI_ICON_INFO, LCD_ICON_INFO}, {XIAOTAI_ICON_SPEAKER_OFF, LCD_ICON_VOLUME_OFF},
        {XIAOTAI_ICON_CALL_OUT, LCD_ICON_CALL_OUT}, {XIAOTAI_ICON_CALL_IN, LCD_ICON_CALL_IN},
        {XIAOTAI_ICON_CALL_MISSED, LCD_ICON_CALL_MISSED}, {XIAOTAI_ICON_PLAY, LCD_ICON_PLAY},
    };
    for (size_t i = 0; name && i < sizeof(icons) / sizeof(icons[0]); ++i)
        if (!strcmp(name, icons[i].name)) return icons[i].glyph;
    return NULL;
}

const char *cp_wifi_icon(int32_t level)
{
    if (level < 0) return LCD_ICON_WIFI_OFF;
    if (level == 0) return LCD_ICON_WIFI_0;
    if (level == 1) return LCD_ICON_WIFI_1;
    return level == 2 ? LCD_ICON_WIFI_2 : LCD_ICON_WIFI;
}

void cp_duration(char *out, size_t size, int32_t seconds)
{
    const unsigned s = seconds > 0 ? (unsigned)seconds : 0U;
    if (s >= 3600U) (void)snprintf(out, size, "%u:%02u:%02u", s / 3600U, s / 60U % 60U, s % 60U);
    else (void)snprintf(out, size, "%02u:%02u", s / 60U, s % 60U);
}

/* --------------------------------------------------------------- controls */

static void ctl_event(lv_event_t *event)
{
    cp_ctl_t *c = lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    /* The circle of a round button shows the press of its whole touch area. */
    if (c->badge && code == LV_EVENT_PRESSED) lv_obj_add_state(c->badge, LV_STATE_PRESSED);
    if (c->badge && (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST))
        lv_obj_remove_state(c->badge, LV_STATE_PRESSED);
    xiaotai_ui_input_t input;
    switch (code) {
    case LV_EVENT_CLICKED: input = XIAOTAI_UI_INPUT_TAP; break;
    case LV_EVENT_PRESSED:
        c->down = c->hold;
        input = XIAOTAI_UI_INPUT_PRESS;
        break;
    case LV_EVENT_PRESSING:
        if (!c->down) return;
        input = XIAOTAI_UI_INPUT_HOLD_REFRESH;
        break;
    case LV_EVENT_DELETE:
        c->obj = c->label = c->icon = c->badge = NULL;
        if (!c->down) return;
        c->down = false;
        input = XIAOTAI_UI_INPUT_RELEASE;
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (c->hold && !c->down) return;
        c->down = false;
        input = XIAOTAI_UI_INPUT_RELEASE;
        break;
    case LV_EVENT_LONG_PRESSED: input = XIAOTAI_UI_INPUT_LONG_PRESS; break;
    default: return;
    }
    xiaotai_ui_host_input(c->layer->s->host, c->layer->index, c->element, c->index, input, 0, NULL);
}

void cp_bind(cp_ctl_t *ctl, cp_layer_t *layer, lv_obj_t *obj, uint8_t element, uint16_t index)
{
    ctl->layer = layer;
    ctl->obj = obj;
    ctl->element = element;
    ctl->index = index;
    ctl->tone = -1;
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_style(obj, &layer->s->st.focus, LV_STATE_USER_1);
    lv_obj_add_event_cb(obj, ctl_event, LV_EVENT_ALL, ctl);
}

int cp_action_tone(const xiaotai_view_action_t *action)
{
    if (action->style == XIAOTAI_STYLE_DESTRUCTIVE) return CP_TONE_DESTRUCTIVE;
    if (action->style == XIAOTAI_STYLE_POSITIVE) return CP_TONE_POSITIVE;
    if (action->style == XIAOTAI_STYLE_QUIET) return CP_TONE_QUIET;
    return action->role == XIAOTAI_ROLE_PRIMARY && cp_some(action->label) ? CP_TONE_ACCENT : CP_TONE_NEUTRAL;
}

static void set_tone(cp_ctl_t *ctl, lv_obj_t *obj, int tone)
{
    cp_state_t *s = ctl->layer->s;
    if (ctl->tone == tone) return;
    if (ctl->tone >= 0) {
        lv_obj_remove_style(obj, &s->st.tone[ctl->tone], 0);
        lv_obj_remove_style(obj, &s->st.tone_down[ctl->tone], LV_STATE_PRESSED);
    }
    lv_obj_add_style(obj, &s->st.tone[tone], 0);
    lv_obj_add_style(obj, &s->st.tone_down[tone], LV_STATE_PRESSED);
    /* Disabled after the tone, so it wins. */
    lv_obj_remove_style(obj, &s->st.disabled, LV_STATE_DISABLED);
    lv_obj_add_style(obj, &s->st.disabled, LV_STATE_DISABLED);
    ctl->tone = (int8_t)tone;
}

lv_obj_t *cp_button(cp_ctl_t *ctl, cp_layer_t *layer, lv_obj_t *parent, uint16_t index, bool round)
{
    cp_state_t *s = layer->s;
    lv_obj_t *obj = cp_obj(parent, round ? &s->st.badge : &s->st.button);
    if (round) {
        const int32_t side = cp_px(s, 52);
        lv_obj_set_size(obj, side, side);
    }
    cp_bind(ctl, layer, obj, XIAOTAI_UI_ELEMENT_ACTION, index);
    ctl->icon = cp_label(obj, &s->st.icon);
    if (round) lv_obj_center(ctl->icon);
    else ctl->label = cp_label(obj, NULL);
    return obj;
}

void cp_button_set(cp_ctl_t *ctl, const char *label, const char *glyph, int tone, bool enabled)
{
    if (!ctl->obj) return;
    set_tone(ctl, ctl->obj, tone);
    cp_show(ctl->icon, glyph != NULL);
    if (glyph) cp_text(ctl->icon, glyph);
    if (ctl->label) {
        cp_show(ctl->label, cp_some(label));
        cp_text(ctl->label, label);
        /* Long words take the small face, so two buttons still share a row. */
        const cp_state_t *s = ctl->layer->s;
        lv_point_t size;
        lv_text_get_size(&size, label ? label : "", s->text, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        lv_obj_set_style_text_font(ctl->label, size.x > cp_px(s, 112) ? s->small : s->text, 0);
    }
    cp_enable(ctl->obj, enabled);
}

lv_obj_t *cp_round(cp_ctl_t *ctl, cp_layer_t *layer, lv_obj_t *parent, uint16_t index, int32_t diameter)
{
    cp_state_t *s = layer->s;
    lv_obj_t *obj = cp_obj(parent, &s->st.round);
    cp_bind(ctl, layer, obj, XIAOTAI_UI_ELEMENT_ACTION, index);
    ctl->badge = cp_obj(obj, &s->st.badge);
    lv_obj_set_size(ctl->badge, diameter, diameter);
    ctl->icon = cp_label(ctl->badge, &s->st.icon);
    lv_obj_center(ctl->icon);
    ctl->label = cp_label(obj, NULL);
    return obj;
}

void cp_round_set(cp_ctl_t *ctl, const char *label, const char *glyph, int tone, bool enabled)
{
    if (!ctl->obj) return;
    /* A quiet circle still shows as one. */
    set_tone(ctl, ctl->badge, tone == CP_TONE_QUIET ? CP_TONE_NEUTRAL : tone);
    /* Without an icon the words go into the circle. */
    const bool inside = !glyph && cp_some(label);
    const cp_state_t *s = ctl->layer->s;
    lv_obj_set_style_text_font(ctl->icon, inside ? s->small : s->icons, 0);
    cp_show(ctl->icon, glyph != NULL || inside);
    cp_text(ctl->icon, glyph ? glyph : inside ? label : "");
    cp_show(ctl->label, cp_some(label) && !inside);
    cp_text(ctl->label, inside ? "" : label);
    lv_obj_set_state(ctl->badge, LV_STATE_DISABLED, !enabled);
    lv_obj_set_style_text_color(ctl->label, lv_color_hex(enabled ? CP_TEXT : CP_FAINT), 0);
    cp_enable(ctl->obj, enabled);
}

/* ------------------------------------------------------------------- rows */

/* Where a row puts its parts, from its top left corner. */
typedef struct { int32_t pad, glyph_w, mark_w, gap, width; } row_geometry_t;

static row_geometry_t row_geometry(const cp_state_t *s, const cp_ctl_t *c)
{
    row_geometry_t g = {.pad = cp_px(s, 18), .glyph_w = c->glyph ? cp_px(s, 28) : 0,
        .mark_w = c->mark ? cp_px(s, 20) : 0, .gap = cp_px(s, 14)};
    const int32_t margin = cp_px(s, 14), gap = cp_px(s, 8);
    g.width = c->tile ? (s->width - 2 * margin - gap) / 2 : s->width - 2 * margin;
    return g;
}

static void draw_text(lv_layer_t *layer, const lv_font_t *font, const char *text, uint32_t color, lv_area_t area)
{
    if (!text || !text[0]) return;
    lv_draw_label_dsc_t dsc;
    lv_draw_label_dsc_init(&dsc);
    dsc.font = font;
    dsc.color = lv_color_hex(color);
    dsc.text = text;   /* the row's own copy outlives the draw */
    lv_draw_label(layer, &dsc, &area);
}

static void row_draw(lv_event_t *event)
{
    const cp_ctl_t *c = lv_event_get_user_data(event);
    const cp_state_t *s = c->layer->s;
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t at;
    lv_obj_get_coords(c->obj, &at);
    const row_geometry_t g = row_geometry(s, c);
    const int32_t h = lv_area_get_height(&at);
    const lv_font_t *face = c->small_label ? s->small : s->text;
    const int32_t line = lv_font_get_line_height(face), small = lv_font_get_line_height(s->small);
    const int32_t icon = lv_font_get_line_height(s->icons);
    if (c->tile) {
        /* An icon at the top, the words at the foot. */
        if (c->glyph)
            draw_text(layer, s->icons, c->glyph, c->glyph_color,
                      (lv_area_t){at.x1 + g.pad, at.y1 + g.pad, at.x2 - g.pad, at.y1 + g.pad + icon});
        const int32_t text_y = at.y2 - g.pad - line - (c->detail ? small : 0);
        draw_text(layer, face, c->text, c->text_color, (lv_area_t){at.x1 + g.pad, text_y, at.x2 - g.pad, text_y + line});
        if (c->detail)
            draw_text(layer, s->small, c->detail, CP_MUTED,
                      (lv_area_t){at.x1 + g.pad, text_y + line, at.x2 - g.pad, text_y + line + small});
        return;
    }
    int32_t x = at.x1 + g.pad;
    if (c->glyph) {
        const int32_t y = at.y1 + (h - icon) / 2;
        draw_text(layer, s->icons, c->glyph, c->glyph_color, (lv_area_t){x, y, x + g.glyph_w + 4, y + icon});
        x += g.glyph_w + g.gap;
    }
    const int32_t right = at.x2 - g.pad - (c->mark ? g.mark_w + cp_px(s, 10) : 0);
    const int32_t block = line + (c->detail ? small + cp_px(s, 2) : 0);
    const int32_t y = at.y1 + (h - block) / 2;
    draw_text(layer, face, c->text, c->text_color, (lv_area_t){x, y, right, y + line});
    if (c->detail)
        draw_text(layer, s->small, c->detail, CP_MUTED, (lv_area_t){x, y + line + cp_px(s, 2), right, y + block});
    if (c->mark) {
        const int32_t mark_h = lv_font_get_line_height(s->icons_small);
        const int32_t my = at.y1 + (h - mark_h) / 2;
        draw_text(layer, s->icons_small, c->mark, c->mark_color, (lv_area_t){at.x2 - g.pad - g.mark_w - 4, my, at.x2 - g.pad + 4, my + mark_h});
    }
}

lv_obj_t *cp_row(cp_ctl_t *ctl, cp_layer_t *layer, lv_obj_t *parent, uint16_t index, bool tile)
{
    cp_state_t *s = layer->s;
    lv_obj_t *obj = cp_obj(parent, tile ? &s->st.tile : &s->st.row);
    cp_bind(ctl, layer, obj, XIAOTAI_UI_ELEMENT_ITEM, index);
    ctl->tile = tile;
    lv_obj_add_style(obj, &s->st.pressed, LV_STATE_PRESSED);
    lv_obj_add_style(obj, &s->st.row_on, LV_STATE_CHECKED);
    lv_obj_add_event_cb(obj, row_draw, LV_EVENT_DRAW_MAIN, ctl);
    return obj;
}

/* As much of `text` as `width` takes, and dots for the rest, written to out. */
static size_t fit(char *out, const char *text, const lv_font_t *font, int32_t width)
{
    const size_t size = strlen(text);
    lv_point_t drawn;
    lv_text_get_size(&drawn, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (drawn.x <= width) {
        memcpy(out, text, size + 1U);
        return size + 1U;
    }
    size_t low = 0, high = size;
    while (low < high) {
        size_t middle = (low + high + 1U) / 2U;
        while (middle > low && ((unsigned char)text[middle] & 0xc0U) == 0x80U) --middle;
        if (middle == low) {
            middle = (low + high + 1U) / 2U;
            while (middle < high && ((unsigned char)text[middle] & 0xc0U) == 0x80U) ++middle;
        }
        memcpy(out, text, middle);
        memcpy(out + middle, "...", 4U);
        lv_text_get_size(&drawn, out, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (drawn.x <= width) low = middle;
        else high = middle - 1U;
        while (high > low && ((unsigned char)text[high] & 0xc0U) == 0x80U) --high;
    }
    memcpy(out, text, low);
    memcpy(out + low, "...", 4U);
    return low + 4U;
}

void cp_row_set(cp_ctl_t *ctl, const xiaotai_view_item_t *item, bool focused, bool tile)
{
    if (!ctl->obj) return;
    cp_state_t *s = ctl->layer->s;
    const bool inert = !item->intent || (item->state & (XIAOTAI_STATE_DISABLED | XIAOTAI_STATE_BUSY));
    const bool checked = (item->state & XIAOTAI_STATE_CHECKED) != 0;
    ctl->tile = tile;
    ctl->glyph = cp_icon(item->icon);
    ctl->mark = checked ? LCD_ICON_CHECK : (item->state & XIAOTAI_STATE_BUSY) ? LCD_ICON_MORE :
                item->intent && !tile ? LCD_ICON_NEXT : NULL;
    ctl->glyph_color = inert && item->intent ? CP_FAINT : CP_ACCENT;
    ctl->text_color = inert && item->intent ? CP_FAINT : CP_TEXT;
    ctl->mark_color = checked ? CP_ACCENT : CP_FAINT;
    const row_geometry_t g = row_geometry(s, ctl);
    const int32_t room = tile ? g.width - 2 * g.pad :
        g.width - 2 * g.pad - (ctl->glyph ? g.glyph_w + g.gap : 0) - (ctl->mark ? g.mark_w + cp_px(s, 10) : 0);
    const char *label = item->label ? item->label : "";
    const char *detail = cp_some(item->detail) ? item->detail : NULL;
    /* A line of information too long for the large face reads in the small one. */
    lv_point_t size;
    lv_text_get_size(&size, label, s->text, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    ctl->small_label = !item->intent && !tile && size.x > room;
    const size_t need = strlen(label) + (detail ? strlen(detail) : 0U) + 10U;
    char *text = xiaotai_mem_alloc(XIAOTAI_MEM_BULK, need);
    if (text) {
        const size_t used = fit(text, label, ctl->small_label ? s->small : s->text, room > 0 ? room : 1);
        ctl->detail = detail ? text + used : NULL;
        if (detail) (void)fit(text + used, detail, s->small, room > 0 ? room : 1);
    } else {
        ctl->detail = NULL;
    }
    xiaotai_mem_free(ctl->text);
    ctl->text = text;
    if (tile) lv_obj_remove_style(ctl->obj, &s->st.row_tall, 0);
    else if (detail) lv_obj_add_style(ctl->obj, &s->st.row_tall, 0);
    else lv_obj_remove_style(ctl->obj, &s->st.row_tall, 0);
    /* Information is read, not pressed: it needs no fingertip's height. */
    if (!item->intent && !tile) lv_obj_set_height(ctl->obj, cp_px(s, detail ? 72 : ctl->small_label ? 40 : 52));
    else lv_obj_remove_local_style_prop(ctl->obj, LV_STYLE_HEIGHT, 0);
    cp_show(ctl->obj, !(item->state & XIAOTAI_STATE_HIDDEN));
    lv_obj_set_state(ctl->obj, LV_STATE_CHECKED, checked);
    /* Only what can be chosen shows the key focus. */
    lv_obj_set_state(ctl->obj, LV_STATE_USER_1, focused && item->intent);
    /* Plain information lies flat; what can be chosen is raised. */
    lv_obj_set_style_bg_opa(ctl->obj, item->intent || tile ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    if (inert) lv_obj_remove_flag(ctl->obj, LV_OBJ_FLAG_CLICKABLE);
    else lv_obj_add_flag(ctl->obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_invalidate(ctl->obj);
}

void cp_ctl_free(cp_ctl_t *ctl)
{
    xiaotai_mem_free(ctl->text);
    ctl->text = NULL;
    ctl->detail = NULL;
}

bool cp_measure_obj(lv_obj_t *obj, uint8_t layer, uint8_t element, uint16_t index, xiaotai_ui_control_t *out)
{
    if (!obj || !lv_obj_is_visible(obj)) return false;
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    /* A row scrolled out of sight is not there to press. */
    for (lv_obj_t *parent = lv_obj_get_parent(obj); parent; parent = lv_obj_get_parent(parent)) {
        lv_area_t shown;
        lv_obj_get_coords(parent, &shown);
        if (!lv_area_intersect(&area, &area, &shown)) return false;
    }
    if (out)
        *out = (xiaotai_ui_control_t){.x = (int16_t)area.x1, .y = (int16_t)area.y1,
            .width = (uint16_t)lv_area_get_width(&area), .height = (uint16_t)lv_area_get_height(&area),
            .layer = layer, .element = element, .index = index};
    return true;
}

bool cp_measure(const cp_ctl_t *ctl, uint8_t layer, xiaotai_ui_control_t *out)
{
    return cp_measure_obj(ctl->obj, layer, ctl->element, ctl->index, out);
}

static void glyph_draw(lv_event_t *event)
{
    lv_obj_t *obj = lv_event_get_current_target_obj(event);
    const char *glyph = lv_obj_get_user_data(obj);
    const lv_font_t *font = lv_event_get_user_data(event);
    if (!glyph || !glyph[0]) return;
    lv_area_t at;
    lv_obj_get_coords(obj, &at);
    lv_draw_label_dsc_t dsc;
    lv_draw_label_dsc_init(&dsc);
    dsc.font = font;
    dsc.color = lv_obj_get_style_text_color(obj, LV_PART_MAIN);
    dsc.align = LV_TEXT_ALIGN_CENTER;
    dsc.text = glyph;   /* a constant */
    const int32_t h = lv_font_get_line_height(font);
    const lv_area_t area = {at.x1, at.y1 + (lv_area_get_height(&at) - h) / 2, at.x2, at.y1 + (lv_area_get_height(&at) - h) / 2 + h};
    lv_draw_label(lv_event_get_layer(event), &dsc, &area);
}

void cp_draw_glyph(lv_obj_t *obj, const char *glyph, const lv_font_t *font)
{
    const bool first = lv_obj_get_user_data(obj) == NULL;
    lv_obj_set_user_data(obj, (void *)glyph);
    if (first) lv_obj_add_event_cb(obj, glyph_draw, LV_EVENT_DRAW_MAIN, (void *)font);
    lv_obj_invalidate(obj);
}

/* ------------------------------------------------------------------- codes */

/* The picture behind a painted code: transparent, as large as the code, in
 * flash. LVGL draws it only where the code cannot be painted. */
#define CODE_SIDE_MAX 360
static const uint8_t blank[((CODE_SIDE_MAX + 7) / 8) * CODE_SIDE_MAX];

#define QR_VERSION_MAX 10

static bool mono_ink(const xiaotai_ui_image_t *m, unsigned x, unsigned y)
{
    return m->data[(size_t)y * ((m->width + 7U) / 8U) + x / 8U] & (0x80U >> (x % 8U));
}

static unsigned gcd(unsigned a, unsigned b)
{
    while (b) { const unsigned rest = a % b; a = b; b = rest; }
    return a;
}

/* The side of the squares a one-bit picture is made of. */
static unsigned mono_cell(const xiaotai_ui_image_t *m)
{
    unsigned cell = gcd(m->width, m->height);
    for (unsigned y = 0; y < m->height && cell > 1; ++y) {
        bool differs = false;
        for (unsigned x = 0; x < m->width; ++x) {
            if (x && mono_ink(m, x, y) != mono_ink(m, x - 1, y)) cell = gcd(cell, x);
            if (y) differs |= mono_ink(m, x, y) != mono_ink(m, x, y - 1);
        }
        if (differs) cell = gcd(cell, y);
    }
    return cell ? cell : 1U;
}

static bool code_ink(const cp_layer_t *l, int32_t x, int32_t y)
{
    const int32_t w = (int32_t)l->code_source.header.w, h = (int32_t)l->code_source.header.h;
    if (l->code_image) {
        const xiaotai_ui_image_t *m = l->code_image;
        return mono_ink(m, (unsigned)(x * (int32_t)m->width / w), (unsigned)(y * (int32_t)m->height / h));
    }
#if LV_USE_QRCODE
    if (l->qr) {
        const int32_t size = qrcodegen_getSize(l->qr);
        return qrcodegen_getModule(l->qr, (int)(x * size / w), (int)(y * size / h));
    }
#endif
    return false;
}

/* Modules straight into the frame, a whole number of pixels each. */
static bool paint_code(void *ctx, const xiaotai_ui_surface_t *t, int16_t widget_x, int16_t widget_y)
{
    const cp_layer_t *l = ctx;
    if (t->pixel != XIAOTAI_PIXEL_RGB565 || (!l->code_image && !l->qr)) return false;
    for (uint16_t row = 0; row < t->height; ++row) {
        uint16_t *out = (uint16_t *)(void *)(t->pixels + (size_t)row * t->stride);
        const int32_t y = (int32_t)t->y + row - widget_y;
        for (uint16_t col = 0; col < t->width; ++col)
            out[col] = code_ink(l, (int32_t)t->x + col - widget_x, y) ? 0x0000U : 0xffffU;
    }
    return true;
}

void cp_code_drop(cp_layer_t *l)
{
    if (l->picture && (l->code_image || l->qr)) (void)xiaotai_ui_host_painter(l->s->host, l->picture, NULL, NULL);
    xiaotai_mem_free(l->qr);
    l->qr = NULL;
    l->code_image = NULL;
    l->code_side = 0;
}

bool cp_code_show(cp_layer_t *l, const char *image, const char *payload, int32_t side)
{
    cp_state_t *s = l->s;
    if (!l->picture || !l->plate) return false;
    if (side > CODE_SIDE_MAX) side = CODE_SIDE_MAX;
    const xiaotai_ui_image_t *m = image ? xiaotai_ui_image_find(image) : NULL;
    const bool mono = m && m->format == XIAOTAI_IMAGE_MONO1 && m->width && m->height;
    const bool colour = m && m->width && m->height &&
                        (m->format == XIAOTAI_IMAGE_RGB565 || m->format == XIAOTAI_IMAGE_RGB565A8);
    if (mono && l->code_image == m && l->code_side == side) return true;
    cp_code_drop(l);
    if (colour) {
        /* A picture in flash is drawn from where it is. */
        const bool alpha = m->format == XIAOTAI_IMAGE_RGB565A8;
        l->code_source = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC,
            .cf = alpha ? LV_COLOR_FORMAT_RGB565A8 : LV_COLOR_FORMAT_RGB565, .w = m->width, .h = m->height,
            .stride = (uint32_t)m->width * 2U}, .data_size = (uint32_t)m->width * m->height * (alpha ? 3U : 2U),
            .data = m->data};
        const int32_t longest = m->width > m->height ? m->width : m->height;
        lv_image_set_src(l->picture, &l->code_source);
        lv_image_set_inner_align(l->picture, longest > side ? LV_IMAGE_ALIGN_CONTAIN : LV_IMAGE_ALIGN_CENTER);
        lv_obj_set_size(l->picture, longest > side ? side : m->width, longest > side ? side : m->height);
        lv_obj_center(l->picture);
        lv_obj_set_size(l->plate, side, side);
        lv_obj_set_style_bg_opa(l->plate, LV_OPA_TRANSP, 0);
        l->code_side = side;
        return true;
    }
    int32_t columns = 0, rows = 0;
    if (mono) {
        const unsigned cell = mono_cell(m);
        columns = (int32_t)(m->width / cell);
        rows = (int32_t)(m->height / cell);
    }
#if LV_USE_QRCODE
    else if (cp_some(payload)) {
        const size_t bytes = qrcodegen_BUFFER_LEN_FOR_VERSION(QR_VERSION_MAX);
        l->qr = xiaotai_mem_alloc(XIAOTAI_MEM_BULK, 2U * bytes);
        if (!l->qr) return false;
        if (!qrcodegen_encodeText(payload, l->qr + bytes, l->qr, qrcodegen_Ecc_MEDIUM, 1, QR_VERSION_MAX,
                                  qrcodegen_Mask_AUTO, true)) {
            xiaotai_mem_free(l->qr);
            l->qr = NULL;
            return false;
        }
        columns = rows = qrcodegen_getSize(l->qr);
    }
#else
    (void)payload;
#endif
    if (columns <= 0 || rows <= 0) return false;
    /* A quiet margin of white around it, every module the same whole number of pixels. */
    const int32_t margin = cp_px(s, 12), inner = side - 2 * margin;
    const int32_t longest = columns > rows ? columns : rows;
    const int32_t k = inner / longest;
    const int32_t w = k >= 1 ? columns * k : columns * inner / longest;
    const int32_t h = k >= 1 ? rows * k : rows * inner / longest;
    if (w <= 0 || h <= 0) {
        cp_code_drop(l);
        return false;
    }
    l->code_image = mono ? m : NULL;
    const uint32_t stride = ((uint32_t)w + 7U) / 8U;
    l->code_source = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_A1,
        .w = (uint32_t)w, .h = (uint32_t)h, .stride = stride}, .data_size = stride * (uint32_t)h, .data = blank};
    lv_image_set_src(l->picture, &l->code_source);
    lv_image_set_inner_align(l->picture, LV_IMAGE_ALIGN_TOP_LEFT);
    lv_obj_set_size(l->picture, w, h);
    lv_obj_center(l->picture);
    lv_obj_set_size(l->plate, w + 2 * margin, h + 2 * margin);
    lv_obj_set_style_bg_opa(l->plate, LV_OPA_COVER, 0);
    if (xiaotai_ui_host_painter(s->host, l->picture, paint_code, l) != XIAOTAI_OK) {
        cp_code_drop(l);
        return false;
    }
    l->code_side = side;
    return true;
}
