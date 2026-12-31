// SPDX-License-Identifier: MIT
#include <stdio.h>
#include <string.h>
#include "lcd_internal.h"
#include "lcd_clock.h"
#include "lcd_face.h"
#include "lcd_face_live.h"
#include "xiaotai/theme_lcd_simple_face.h"
#include "../assets/lcd_phone_key.h"

enum { COLUMNS_MAX = 4, BAR_Y = 3, BAR_H = 28, FOOT_GAP = 6, FOOT_BOTTOM = 8, MARGIN = 12 };

static bool named(const char *key, const char *name) { return key && !strcmp(key, name); }

/* Over an actor's scenery (a room, lcd_face_live_scenery) the page has no ground of its own: what stands on
 * it gets a dark one, and the hint under her own words is warm. */
enum { SCENERY_HINT = 0xfff0d2 };
static void scenery_ground(const lcd_layer_t *out, lv_obj_t *obj, lv_opa_t opacity)
{
    if (!out->scenery) return;
    lv_obj_set_style_bg_color(obj, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(obj, opacity, 0);
    lv_obj_set_style_radius(obj, LV_RADIUS_CIRCLE, 0);
}

static bool action_visible(const xiaotai_view_action_t *action)
{
    return !(action->state & XIAOTAI_STATE_HIDDEN);
}

static bool has_label(const xiaotai_view_action_t *action) { return action->label && action->label[0]; }

static bool action_enabled(const xiaotai_view_action_t *action)
{
    return action->intent && !(action->state & (XIAOTAI_STATE_DISABLED | XIAOTAI_STATE_BUSY));
}

static lv_obj_t *line(lcd_state_t *s, lv_obj_t *parent, uint32_t color)
{
    lv_obj_t *label = lcd_label(parent, s->m.text, color);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    return label;
}

static void center_line(lv_obj_t *label)
{
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
}

/* Without the animated face the face's box shows the simple face
 * (xiaotai/theme_lcd_simple_face.h): drawn with the box, its look and how far
 * its mouth is open kept in the box's user data (look | open << 8). */
static void simple_face_draw(lv_event_t *event)
{
    lv_obj_t *box = lv_event_get_current_target_obj(event);
    const uintptr_t packed = (uintptr_t)lv_obj_get_user_data(box);
    const xiaotai_theme_lcd_simple_face_t face = {.look = (uint8_t)packed, .open = (uint8_t)(packed >> 8),
                                                   .ink = LCD_ACCENT, .blush = 0xff7898};
    lv_area_t at;
    lv_obj_get_coords(box, &at);
    const int32_t w = lv_area_get_width(&at), h = lv_area_get_height(&at);
    /* It takes 0.72 of its size across and 0.58 down (0.31 above the middle);
     * nine tenths of what the box gives. */
    const int32_t across = w * 100 / 72, down = h * 100 / 58;
    const int32_t size = (across < down ? across : down) * 9 / 10;
    xiaotai_theme_lcd_simple_draw(lv_event_get_layer(event), at.x1 + w / 2,
                                  at.y1 + (h - size * 58 / 100) / 2 + size * 31 / 100, size, &face);
}

static void simple_face_set(lv_obj_t *box, const xiaotai_view_t *view)
{
    const uintptr_t packed = xiaotai_theme_lcd_simple_look(view->emotion, view->phase) |
                             (uintptr_t)(view->level > 3 ? 3 : view->level) << 8;
    if ((uintptr_t)lv_obj_get_user_data(box) == packed) return;
    lv_obj_set_user_data(box, (void *)packed);
    lv_obj_invalidate(box);
}

static void face_placeholder(lcd_state_t *s, lcd_layer_t *out, const xiaotai_view_t *view)
{
    const lcd_box_t face = lcd_home_face_box(s, view, 220, 108);
    out->face = lcd_panel(out->root, face, LCD_BACKGROUND, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(out->face, simple_face_draw, LV_EVENT_DRAW_MAIN_END, NULL);
    simple_face_set(out->face, view);
}

/* The brand mark: a rounded square with two eyes, as tall as a line of text. */
static lv_obj_t *brand_mark(lcd_state_t *s, lv_obj_t *parent)
{
    const lcd_box_t bar = lcd_scale(&s->layout, (lcd_box_t){MARGIN, BAR_Y, 0, BAR_H});
    const int32_t side = lcd_line_height(s);
    const lcd_box_t box = {bar.x, bar.y + (bar.height - side) / 2, side, side};
    lv_obj_t *mark = lcd_panel(parent, box, 0x72def8, LV_OPA_COVER, side * 3 / 10);
    for (int32_t i = 0; i < 2; ++i) {
        (void)lcd_panel(mark, (lcd_box_t){side * (4 + i * 9) / 20, side * 7 / 20, side * 3 / 20, side * 5 / 20},
                        0x07151c, LV_OPA_COVER, LV_RADIUS_CIRCLE);
    }
    return mark;
}

bool lcd_home_desk(const xiaotai_view_t *view)
{
    return view->kind == XIAOTAI_VIEW_CLOCK && (view->flags & XIAOTAI_VIEW_CALENDAR);
}

void lcd_home_build(lcd_state_t *s, lcd_layer_t *out, const xiaotai_view_t *view, uint8_t layer)
{
    out->mark = brand_mark(s, out->root);
    out->title = line(s, out->root, LCD_TEXT);
    out->status = line(s, out->root, LCD_ACCENT);
    if (lcd_home_desk(view)) out->desk = lcd_clock_open(s, out->root);
    if (out->desk) {
        /* drawn by the desk clock */
    } else if (view->kind == XIAOTAI_VIEW_CLOCK) {
        out->clock = line(s, out->root, LCD_TEXT);
        lv_obj_set_style_text_font(out->clock, s->m.number, 0);
        center_line(out->clock);
        /* Time and date are one group around the upper third; the date follows
         * the digits, whatever their size. */
        const int32_t digits = lv_font_get_line_height(s->m.number), text = lcd_line_height(s), gap = lcd_dp(s, 12);
        const lcd_box_t middle = lcd_scale(&s->layout, (lcd_box_t){16, 96, 288, 0});
        const int32_t top = middle.y - (digits + gap + text) / 2;
        lcd_place(out->clock, (lcd_box_t){middle.x, top, middle.width, digits});
        out->date = line(s, out->root, LCD_MUTED);
        center_line(out->date);
        lcd_place(out->date, (lcd_box_t){middle.x, top + digits + gap, middle.width, text});
    } else {
        if (s->emotion) out->face = lcd_face_live_build(s, out->root, view);
        else face_placeholder(s, out, view);
        out->scenery = out->face && lcd_face_live_scenery(s);
        /* It may reach under the words above it, never over them. */
        if (out->face && !lcd_face_live_acted(s)) lv_obj_move_to_index(out->face, 0);
        if (s->variant && (s->variant->features & XIAOTAI_THEME_LCD_HOME_CLOCK) && view->kind == XIAOTAI_VIEW_HOME)
            out->clock = line(s, out->root, LCD_MUTED);
    }
    out->caption_panel = lcd_panel(out->root, (lcd_box_t){0}, 0, LV_OPA_TRANSP, 0);
    /* The box of the words, over the ground the panel may reach down with: it shows one page of them. */
    out->words = lcd_panel(out->caption_panel, (lcd_box_t){0}, 0, LV_OPA_TRANSP, 0);
    out->body = lcd_label(out->words, s->m.text, LCD_MUTED);
    center_line(out->body);
    lv_obj_set_style_text_line_space(out->body, lcd_dp(s, 4), 0);
    lv_obj_set_width(out->body, lcd_scale(&s->layout, (lcd_box_t){0, 0, 288, 0}).width);
    lv_label_set_long_mode(out->body, LV_LABEL_LONG_WRAP);
    lv_obj_align(out->body, LV_ALIGN_BOTTOM_MID, 0, 0);
    if (out->scenery) {
        /* What she asks of whoever is there, on the line under her own words. */
        out->hint = line(s, out->words, SCENERY_HINT);
        center_line(out->hint);
    }
    for (uint16_t i = 0; i < XIAOTAI_VIEW_ACTIONS_MAX; ++i)
        lcd_bind(&out->action[i], s, out->root, layer, XIAOTAI_UI_ELEMENT_ACTION, i);
    for (uint16_t i = 0; i < XIAOTAI_VIEW_INDICATORS_MAX; ++i)
        lcd_bind(&out->indicator[i], s, out->root, layer, XIAOTAI_UI_ELEMENT_INDICATOR, i);
}

/* The round button of a home screen. A call button with words is one of the
 * buttons along the bottom, like the others that say what they do. */
static bool call_shortcut(const xiaotai_view_action_t *a)
{
    return named(a->icon, XIAOTAI_ICON_PHONE) && !has_label(a);
}

/* The phone key is a picture: the green disc with the handset cut out, as the
 * earlier firmware had it (assets/lcd_phone_key.c), reduced to the key. */
static void phone_key(lcd_control_t *control, lcd_box_t box, bool enabled)
{
    lcd_visible(control->obj, true);
    lcd_place(control->obj, box);
    lv_obj_set_style_bg_opa(control->obj, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(control->obj, LV_OPA_TRANSP, LV_STATE_PRESSED);
    lcd_visible(control->badge, false);
    lcd_visible(control->icon, false);
    lcd_visible(control->label, false);
    if (!control->image) {
        control->image = lv_image_create(control->obj);
        lv_obj_remove_flag(control->image, LV_OBJ_FLAG_CLICKABLE);
    }
#if XIAOTAI_THEME_LCD_LARGE_TEXT
    const lv_image_dsc_t *picture = box.width > 64 ? &lcd_phone_key_128 : &lcd_phone_key_64;
#else
    const lv_image_dsc_t *picture = &lcd_phone_key_64;
#endif
    if (lv_image_get_src(control->image) != picture) lv_image_set_src(control->image, picture);
    lv_image_set_scale(control->image, (uint32_t)(box.width * LV_SCALE_NONE / picture->header.w));
    lv_obj_center(control->image);
    lv_obj_set_style_image_opa(control->image, enabled ? LV_OPA_COVER : LV_OPA_50, 0);
    lcd_visible(control->image, true);
    /* A control is made without a click (lcd_bind): the key takes one here, not from whatever
     * button had its place before. */
    lcd_enable(control->obj, enabled);
}

static bool special_action(const lcd_state_t *s, const xiaotai_view_action_t *a, lcd_box_t *box)
{
    const lcd_touch_t *touch = lcd_touch(s);
    const int16_t phone = touch->home_phone, w = touch->pager_w, h = touch->pager_h;
    if (named(a->icon, XIAOTAI_ICON_MENU)) *box = (lcd_box_t){282, BAR_Y, 34, BAR_H};
    else if (call_shortcut(a)) *box = (lcd_box_t){312 - phone, touch->home_phone_y, phone, phone};   /* clear of the edge and of the caption */
    else if (named(a->icon, XIAOTAI_ICON_PREVIOUS)) *box = (lcd_box_t){0, 120 - h / 2, w, h};
    else if (named(a->icon, XIAOTAI_ICON_NEXT)) *box = (lcd_box_t){320 - w, 120 - h / 2, w, h};
    else if (a->role == XIAOTAI_ROLE_BACK && !has_label(a)) *box = (lcd_box_t){2, BAR_Y, 34, BAR_H};
    else return false;
    return true;
}

static bool face_action(const xiaotai_view_action_t *action)
{
    return action->role == XIAOTAI_ROLE_PRIMARY && !has_label(action) && !lcd_icon(action->icon);
}

/* Whether an action of a simple layout is a footer button. `header_back`: the
 * layout draws the way back in its header, so it is none. */
static bool simple_footer(const xiaotai_view_action_t *a, bool header_back)
{
    if (!action_visible(a)) return false;
    if (a->role == XIAOTAI_ROLE_BACK && header_back) return false;
    return has_label(a) || lcd_icon(a->icon) || a->role == XIAOTAI_ROLE_BACK;
}

/* Somebody talks over the face or the desk clock: the conversation's buttons are small and round at the
 * right of the top bar, so that the face, the clock and the words keep the screen. */
static bool talk_over_face(const xiaotai_view_t *view)
{
    return (view->kind == XIAOTAI_VIEW_HOME || lcd_home_desk(view)) && (view->flags & XIAOTAI_VIEW_CONVERSATION);
}

static size_t footer_actions(const lcd_state_t *s, const xiaotai_view_t *view, bool home, bool header_back)
{
    if (home && talk_over_face(view)) return 0;
    size_t count = 0;
    for (size_t i = 0; i < view->action_count && i < XIAOTAI_VIEW_ACTIONS_MAX; ++i) {
        const xiaotai_view_action_t *a = &view->actions[i];
        lcd_box_t box;
        if (home ? action_visible(a) && (has_label(a) || lcd_icon(a->icon)) && !special_action(s, a, &box) :
                   simple_footer(a, header_back)) ++count;
    }
    return count;
}

/* Buttons along the bottom of a canvas `width` x `height` logical units, in
 * rows of at most four. */
static lcd_box_t footer_box(const lcd_state_t *s, size_t index, size_t total, int32_t width, int32_t height)
{
    const int32_t foot = lcd_touch(s)->foot;
    const int32_t rows = (int32_t)((total + COLUMNS_MAX - 1) / COLUMNS_MAX);
    const size_t row = index / COLUMNS_MAX;
    const size_t left = total - row * COLUMNS_MAX;
    const int32_t columns = left < COLUMNS_MAX ? (int32_t)left : COLUMNS_MAX;
    const int32_t stride = (width - 2 * MARGIN + FOOT_GAP) / columns;
    return (lcd_box_t){MARGIN + (int32_t)(index % COLUMNS_MAX) * stride,
        height - FOOT_BOTTOM - (rows - (int32_t)row) * foot - (rows - 1 - (int32_t)row) * FOOT_GAP,
        stride - FOOT_GAP, foot};
}

/* The same on a home screen, in display pixels: on a large screen the buttons
 * stay in the column of the other pages instead of spreading over the glass. */
static lcd_box_t home_footer(const lcd_state_t *s, size_t index, size_t total)
{
    const lcd_layout_t unit = lcd_page_unit(s);
    const lcd_box_t area = lcd_page_area(s);
    const int32_t width = area.width * (int32_t)XIAOTAI_THEME_LCD_LOGICAL_WIDTH / unit.width;
    lcd_box_t box = lcd_scale(&unit, footer_box(s, index, total, width, XIAOTAI_THEME_LCD_LOGICAL_HEIGHT));
    box.x += area.x;
    box.y += s->layout.height - unit.height;   /* measured from the bottom edge */
    return box;
}

static int32_t footer_top(const lcd_state_t *s, size_t total)
{
    return total ? home_footer(s, 0, total).y : s->layout.height;
}

static bool phone_shortcut(const lcd_state_t *s, const xiaotai_view_t *view, lcd_box_t *box)
{
    for (size_t i = 0; i < view->action_count && i < XIAOTAI_VIEW_ACTIONS_MAX; ++i) {
        const xiaotai_view_action_t *a = &view->actions[i];
        if (action_visible(a) && call_shortcut(a) && special_action(s, a, box)) return true;
    }
    return false;
}

/* The two lines of words above the buttons or the edge, clear of the call
 * shortcut where that reaches down beside them. */
static lcd_box_t caption_box(const lcd_state_t *s, const xiaotai_view_t *view)
{
    const size_t total = footer_actions(s, view, true, false);
    const int32_t bottom = footer_top(s, total) - lcd_dp(s, total ? 4 : 6);
    const int32_t h = 2 * lcd_line_height(s) + lcd_dp(s, 4);
    lcd_box_t box = lcd_scale(&s->layout, (lcd_box_t){16, 0, 288, 0}), phone;
    if (phone_shortcut(s, view, &phone) && view->kind == XIAOTAI_VIEW_HOME) {
        phone = lcd_scale(&s->layout, phone);
        if (phone.y + phone.height > bottom - h) {
            const int32_t side = s->layout.width - phone.x + lcd_dp(s, 4);
            box.x = side;
            box.width = s->layout.width - 2 * side;
        }
    }
    return (lcd_box_t){box.x, bottom - h, box.width, h};
}

lcd_box_t lcd_home_face_box(const lcd_state_t *s, const xiaotai_view_t *view, int32_t width, int32_t height)
{
    lcd_box_t box = lcd_face_box(&s->layout, width, height, lcd_face_preview(view));
    if (lcd_face_preview(view) || !footer_actions(s, view, true, false)) return box;
    /* Above the words: the mouth ends some units before the canvas does, and what reaches into
     * the bar is only brows. */
    const int32_t below = box.height * 10 / LCD_FACE_HEIGHT, above = box.height * 14 / LCD_FACE_HEIGHT;
    const int32_t room = caption_box(s, view).y - box.height + below;
    const int32_t bar = lcd_scale(&s->layout, (lcd_box_t){0, 0, 0, BAR_Y + BAR_H}).height - above;
    if (box.y > room) box.y = room > bar ? room : bar;
    return box;
}

static int32_t footer_units_top(const lcd_state_t *s, size_t total, int32_t width, int32_t height)
{
    return total ? footer_box(s, 0, total, width, height).y : height;
}

/* Signal strength: the whole fan faint, the reached arcs lit over it. */
static void wifi_indicator(lcd_state_t *s, lcd_control_t *control, int32_t level)
{
    static const char *const lit[] = {LCD_ICON_WIFI_0, LCD_ICON_WIFI_1, LCD_ICON_WIFI_2, LCD_ICON_WIFI};
    const bool down = level < 0;
    lv_obj_set_style_text_font(control->label, s->m.icons, 0);
    lv_obj_set_width(control->label, LV_SIZE_CONTENT);
    lcd_text(control->label, down ? LCD_ICON_WIFI_OFF : LCD_ICON_WIFI);
    lv_obj_set_style_text_color(control->label, lv_color_hex(down ? LCD_MUTED : LCD_FAINT), 0);
    lv_obj_align(control->label, LV_ALIGN_CENTER, 0, 0);
    lcd_visible(control->label, true);
    lcd_visible(control->icon, !down);
    if (down) return;
    lcd_text(control->icon, lit[level > 3 ? 3 : level]);
    lv_obj_set_style_text_color(control->icon, lv_color_hex(level <= 1 ? LCD_WARNING : LCD_TEXT), 0);
    lv_obj_align(control->icon, LV_ALIGN_CENTER, 0, 0);
    lv_obj_move_foreground(control->icon);
}

static void top_bar(lcd_state_t *s, lcd_layer_t *out, const xiaotai_view_t *view, int32_t right)
{
    const lcd_box_t bar = lcd_scale(&s->layout, (lcd_box_t){MARGIN, BAR_Y, 0, BAR_H});
    const int32_t h = lcd_line_height(s), gap = lcd_dp(s, 8), y = bar.y + (bar.height - h) / 2;
    lv_point_t size = {0};
    if (view->title && view->title[0])
        lv_text_get_size(&size, view->title, s->m.text, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    /* A page with a way back shows no brand mark: the arrow takes its place. */
    bool back = false;
    for (size_t i = 0; i < view->action_count && i < XIAOTAI_VIEW_ACTIONS_MAX; ++i)
        back |= action_visible(&view->actions[i]) && view->actions[i].role == XIAOTAI_ROLE_BACK &&
                !has_label(&view->actions[i]);
    lcd_visible(out->mark, !back);
    int32_t x = back ? lcd_scale(&s->layout, (lcd_box_t){38, 0, 0, 0}).x : bar.x + h + gap;
    if (out->clock && view->kind == XIAOTAI_VIEW_HOME) {
        lv_point_t time;
        lv_text_get_size(&time, "00:00", s->m.text, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (out->scenery) {
            /* Over the room the time is in a dark pill: the wall behind it is light at dusk. */
            const int32_t side = lcd_dp(s, 12), above = lcd_dp(s, 4);
            right -= time.x + 2 * side + gap;
            lcd_place(out->clock, (lcd_box_t){right, y - above, time.x + 2 * side, h + 2 * above});
            lv_obj_set_style_pad_top(out->clock, above, 0);
            lv_obj_set_style_text_color(out->clock, lv_color_hex(LCD_TEXT), 0);
            lv_obj_set_style_text_align(out->clock, LV_TEXT_ALIGN_CENTER, 0);
            scenery_ground(out, out->clock, LV_OPA_40);
        } else {
            right -= time.x + gap;
            lcd_place(out->clock, (lcd_box_t){right, y, time.x, h});
            lv_obj_set_style_text_align(out->clock, LV_TEXT_ALIGN_RIGHT, 0);
        }
    }
    const int32_t room = right - gap - x;
    const int32_t title = size.x < room ? size.x : room;
    lcd_place(out->title, (lcd_box_t){x, y, title > 1 ? title : 1, h});
    /* A long press that shows nothing of itself is the title's. */
    for (size_t i = 0; i < view->action_count && i < XIAOTAI_VIEW_ACTIONS_MAX; ++i) {
        const xiaotai_view_action_t *a = &view->actions[i];
        if (a->trigger != XIAOTAI_TRIGGER_LONG_PRESS || has_label(a) || lcd_icon(a->icon) || !action_enabled(a)) continue;
        lcd_control_update(&out->action[i], (lcd_box_t){0, 0, x + title + gap, bar.y + bar.height + gap}, NULL, NULL, true, true,
                           LCD_TONE_QUIET);
        lv_obj_set_style_bg_opa(out->action[i].obj, LV_OPA_TRANSP, LV_STATE_PRESSED);
        break;
    }
    x += title + gap;
    lcd_place(out->status, (lcd_box_t){x, y, right - gap - x > 1 ? right - gap - x : 1, h});
}

/* The desk clock lies between the top bar and the footer, and between the
 * arrows that page to the other home screens. Returns where it left room for
 * the call shortcut. */
static lcd_box_t desk_place(lcd_state_t *s, lcd_layer_t *out, const xiaotai_view_t *view, size_t footer)
{
    bool pager = false, phone = false;
    for (size_t i = 0; i < view->action_count && i < XIAOTAI_VIEW_ACTIONS_MAX; ++i) {
        const xiaotai_view_action_t *a = &view->actions[i];
        if (!action_visible(a)) continue;
        pager |= named(a->icon, XIAOTAI_ICON_PREVIOUS) || named(a->icon, XIAOTAI_ICON_NEXT);
        phone |= call_shortcut(a);
    }
    /* The clock keeps its place while somebody talks over it. */
    pager |= (view->flags & XIAOTAI_VIEW_CONVERSATION) != 0U;
    lcd_box_t area = lcd_scale(&s->layout, (lcd_box_t){pager ? 30 : MARGIN, BAR_Y + BAR_H + 2, 0, 0});
    area.width = s->layout.width - 2 * area.x;
    area.height = (footer ? footer_top(s, footer) - lcd_dp(s, 8) : s->layout.height - lcd_dp(s, 14)) - area.y;
    return lcd_clock_place(out->desk, view, area, phone);
}

/* The buttons of a conversation over the face, right to left from `right` along the top bar, the one
 * that ends it outermost. Returns where they end on the left. */
static int32_t bar_controls(lcd_state_t *s, lcd_layer_t *out, const xiaotai_view_t *view, const size_t *bar,
                            size_t count, int32_t right)
{
    /* As tall as a line and a half of the words beside them, and inside the bar. */
    const lcd_box_t strip = lcd_scale(&s->layout, (lcd_box_t){0, BAR_Y, BAR_H - 2, BAR_H});
    const int32_t fit = strip.width < strip.height - 2 ? strip.width : strip.height - 2;
    const int32_t words = lcd_line_height(s) * 3 / 2, side = words < fit ? words : fit, gap = lcd_dp(s, 6);
    const int32_t y = strip.y + (strip.height - side) / 2;
    for (int pass = 0; pass < 2; ++pass) {
        for (size_t k = count; k-- > 0;) {
            const xiaotai_view_action_t *a = &view->actions[bar[k]];
            if ((a->style == XIAOTAI_STYLE_DESTRUCTIVE) != (pass == 0)) continue;
            lcd_control_t *control = &out->action[bar[k]];
            const char *symbol = lcd_icon(a->icon);
            const lcd_tone_t tone = lcd_action_tone(a);
            if (symbol) {
                right -= gap + side;
                lcd_round_update(control, (lcd_box_t){right, y, side, side}, side, NULL, symbol, action_enabled(a),
                                 tone == LCD_TONE_ACCENT ? LCD_TONE_NEUTRAL : tone);
            } else {
                lv_point_t size = {0};
                lv_text_get_size(&size, a->label, s->m.text, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
                const int32_t width = size.x + 2 * gap;
                right -= gap + width;
                lcd_control_update(control, (lcd_box_t){right, y, width, side}, a->label, NULL, true,
                                   action_enabled(a), tone == LCD_TONE_ACCENT ? LCD_TONE_NEUTRAL : tone);
            }
            lv_obj_set_ext_click_area(control->obj, gap / 2);
        }
    }
    return right;
}

static void home_controls(lcd_state_t *s, lcd_layer_t *out, const xiaotai_view_t *view)
{
    const size_t indicators = view->indicator_count < XIAOTAI_VIEW_INDICATORS_MAX ?
                              view->indicator_count : XIAOTAI_VIEW_INDICATORS_MAX;
    size_t j = 0, total = footer_actions(s, view, true, false), bar[XIAOTAI_VIEW_ACTIONS_MAX], bars = 0;
    bool has_face = false, menu = false;
    const lcd_box_t desk = out->desk ? desk_place(s, out, view, total) : (lcd_box_t){0};
    for (size_t i = 0; i < XIAOTAI_VIEW_ACTIONS_MAX; ++i) {
        lcd_control_t *control = &out->action[i];
        if (i >= view->action_count || !action_visible(&view->actions[i])) {
            lcd_visible(control->obj, false);
            continue;
        }
        const xiaotai_view_action_t *a = &view->actions[i];
        const char *symbol = a->role == XIAOTAI_ROLE_BACK && !a->icon ? LCD_ICON_BACK : lcd_icon(a->icon);
        const bool face = !has_face && face_action(a);
        const bool usable = action_enabled(a);
        control->face = face;
        lcd_box_t box;
        const bool special = special_action(s, a, &box);
        if (!special || !call_shortcut(a)) lcd_visible(control->image, false);
        if (face) {
            box = lcd_face_live_hit(s, view);
            has_face = true;
            lcd_control_update(control, box, NULL, NULL, true, usable, LCD_TONE_QUIET);
            lv_obj_set_style_bg_opa(control->obj, LV_OPA_TRANSP, LV_STATE_PRESSED);
            lv_obj_move_to_index(control->obj, 0);
        } else if (special && call_shortcut(a)) {
            /* The call shortcut: a round green key with a handset. */
            box = lcd_scale(&s->layout, box);
            const int32_t side = box.width < box.height ? box.width : box.height;
            const int32_t limit = lcd_line_height(s) * 3;
            const int32_t round = side < limit ? side : limit;
            box = (lcd_box_t){box.x + box.width - round, box.y + box.height - round, round, round};
            if (out->desk) box = desk;
            phone_key(control, box, usable);
            scenery_ground(out, control->obj, LV_OPA_40);
        } else if (special) {
            const bool pager = named(a->icon, XIAOTAI_ICON_PREVIOUS) || named(a->icon, XIAOTAI_ICON_NEXT);
            menu |= named(a->icon, XIAOTAI_ICON_MENU);
            lcd_control_update(control, lcd_scale(&s->layout, box), NULL, symbol, true, usable, LCD_TONE_QUIET);
            if (pager) lv_obj_set_style_text_color(control->icon, lv_color_hex(out->scenery ? LCD_TEXT : LCD_FAINT), 0);
            if (pager) scenery_ground(out, control->obj, LV_OPA_40);
            lv_obj_set_ext_click_area(control->obj, named(a->icon, XIAOTAI_ICON_MENU) ? lcd_dp(s, 14) : 0);
        } else if ((has_label(a) || symbol) && talk_over_face(view)) {
            bar[bars++] = i;   /* placed once the indicators have theirs */
        } else if (has_label(a) || symbol) {
            /* On a home screen the labelled buttons lead on; none of them is
             * "the" answer, so none takes the accent. */
            const lcd_tone_t tone = lcd_action_tone(a);
            lcd_control_update(control, home_footer(s, j++, total), a->label, symbol, true,
                               usable, tone == LCD_TONE_ACCENT && view->kind != XIAOTAI_VIEW_TALK ? LCD_TONE_NEUTRAL : tone);
        } else {
            lcd_visible(control->obj, false);
        }
    }
    /* Indicators sit left of the menu, or at the edge when there is none. */
    const int32_t first = menu ? 256 : 290;
    int32_t right = lcd_scale(&s->layout, (lcd_box_t){first + 26, 0, 0, 0}).x;
    for (size_t i = 0; i < XIAOTAI_VIEW_INDICATORS_MAX; ++i) {
        lcd_control_t *control = &out->indicator[i];
        if (i >= indicators) { lcd_visible(control->obj, false); continue; }
        const xiaotai_view_indicator_t *item = &view->indicators[i];
        const char *symbol = lcd_icon(item->icon);
        const lcd_box_t box = lcd_scale(&s->layout, (lcd_box_t){first - (int32_t)i * 26, BAR_Y, 24, BAR_H});
        lcd_control_update(control, box, NULL, symbol, symbol != NULL, item->intent != NULL, LCD_TONE_QUIET);
        if (!symbol) continue;
        right = box.x;
        if (named(item->icon, XIAOTAI_ICON_WIFI)) wifi_indicator(s, control, item->level);
        else lv_obj_set_style_text_color(control->icon, lv_color_hex(LCD_MUTED), 0);
    }
    if (bars) right = bar_controls(s, out, view, bar, bars, right);
    top_bar(s, out, view, right);
}

static void update_clock(lcd_layer_t *out, const xiaotai_ui_clock_t *clock)
{
    if (!out->clock) return;
    char time[16] = "--:--", date[40] = "";
    if (clock->valid) {
        static const char *const weekdays[] = {"星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六"};
        snprintf(time, sizeof(time), "%02u:%02u", (unsigned)clock->hour, (unsigned)clock->minute);
        snprintf(date, sizeof(date), "%u月%u日 %s", (unsigned)clock->month, (unsigned)clock->day,
                 weekdays[clock->weekday % 7U]);
    }
    lcd_text(out->clock, time);
    lcd_text(out->date, date);
}

/* Where the caption stands on the page, and what it stands on. */
static void caption_ground(lcd_state_t *s, lcd_layer_t *out, bool words)
{
    const lcd_box_t box = out->caption_at;
    const int32_t edge = (int32_t)s->layout.height - (box.y + box.height);
    if (out->scenery) {
        /* Over a room: no box, the page darkens from above the words down to its edge, and the desk
         * shows through. */
        const int32_t above = 2 * lcd_line_height(s);
        lv_obj_set_style_bg_color(out->caption_panel, lv_color_black(), 0);
        lv_obj_set_style_bg_grad_color(out->caption_panel, lv_color_black(), 0);
        lv_obj_set_style_bg_grad_dir(out->caption_panel, LV_GRAD_DIR_VER, 0);
        lv_obj_set_style_bg_main_opa(out->caption_panel, LV_OPA_TRANSP, 0);
        lv_obj_set_style_bg_grad_opa(out->caption_panel, LV_OPA_50, 0);
        lv_obj_set_style_bg_opa(out->caption_panel, words ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_radius(out->caption_panel, 0, 0);
        lv_obj_set_style_pad_top(out->caption_panel, above, 0);
        lv_obj_set_style_pad_bottom(out->caption_panel, edge, 0);
        lcd_place(out->caption_panel, (lcd_box_t){0, box.y - above, s->layout.width, above + box.height + edge});
        lcd_place(out->words, (lcd_box_t){box.x, 0, box.width, box.height});
        return;
    }
    /* A figure that an actor draws stands where the caption is, and may be as light as the
     * words: they get a ground of their own, for as long as there are any. */
    const bool over = out->face && lcd_face_live_acted(s) && words;
    lv_obj_set_style_bg_color(out->caption_panel, lv_color_hex(LCD_BACKGROUND), 0);
    lv_obj_set_style_bg_opa(out->caption_panel, over ? LV_OPA_80 : LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(out->caption_panel, over ? lcd_dp(s, LCD_RADIUS) : 0, 0);
    /* Down past the edge of the display, so that nothing of her shows below the words. */
    const int32_t below = over ? edge + lcd_dp(s, LCD_RADIUS) : 0;
    lv_obj_set_style_pad_bottom(out->caption_panel, below, 0);
    lcd_place(out->caption_panel, (lcd_box_t){box.x, box.y, box.width, box.height + below});
    lcd_place(out->words, (lcd_box_t){0, 0, box.width, box.height});
}

void lcd_home_lines(lcd_state_t *s, lcd_layer_t *out)
{
    if (!out->home || !out->scenery || !out->caption_panel || out->view_said) return;
    const char *words, *hint;
    lcd_face_live_lines(s, &words, &hint);
    if (words == out->own_words && hint == out->own_hint) return;
    out->own_words = words;
    out->own_hint = hint;
    out->speaker = UINT8_MAX;   /* the view's words set their colour again */
    const lcd_box_t box = out->caption_at;
    const bool asks = hint && hint[0], own = (words && words[0]) || asks;
    /* Her words in place of the page's hint, which comes back when they are over. */
    lv_obj_set_style_text_color(out->body, lv_color_hex(own ? LCD_TEXT : LCD_MUTED), 0);
    lv_obj_set_style_text_align(out->body, LV_TEXT_ALIGN_CENTER, 0);
    lcd_prose(s, out->body, own ? (words ? words : "") : out->view_hint, box.width);
    /* With a hint the words take the upper of the two lines. */
    lv_obj_align(out->body, asks ? LV_ALIGN_TOP_MID : LV_ALIGN_BOTTOM_MID, 0, 0);
    if (out->hint) {
        lcd_text(out->hint, asks ? hint : "");
        lv_obj_set_width(out->hint, box.width);
        lv_obj_align(out->hint, LV_ALIGN_BOTTOM_MID, 0, 0);
    }
    caption_ground(s, out, own || out->view_words);
}

void lcd_home_update(lcd_state_t *s, lcd_layer_t *out, const xiaotai_ui_layer_t *layer,
                     const xiaotai_ui_scene_t *scene)
{
    const xiaotai_view_t *view = &layer->view;
    if (layer->changed & (XIAOTAI_CHANGED_IDENTITY | XIAOTAI_CHANGED_EMOTION)) {
        lcd_face_live_set(s, view, scene);
        if (!s->emotion && out->face) simple_face_set(out->face, view);
    }
    if (layer->changed & (XIAOTAI_CHANGED_FLAGS | XIAOTAI_CHANGED_ACTIONS)) lcd_face_live_place(s, out->face, view);
    if (layer->changed & (XIAOTAI_CHANGED_IDENTITY | XIAOTAI_CHANGED_TITLE)) {
        lcd_text(out->title, view->title);
        lcd_text(out->status, view->status);
    }
    const bool replace = out->desk && lcd_clock_update(out->desk, view, scene);
    if (replace || (layer->changed & (XIAOTAI_CHANGED_IDENTITY | XIAOTAI_CHANGED_TITLE | XIAOTAI_CHANGED_ACTIONS |
                                      XIAOTAI_CHANGED_INDICATORS | XIAOTAI_CHANGED_FLAGS)))
        home_controls(s, out, view);
    /* A one-key home cycles entries without opening a menu. Show what
     * confirmation will open, but never displace a live caption. */
    const bool key_home = view->kind == XIAOTAI_VIEW_HOME && view->item_count &&
        layer->focus_kind == XIAOTAI_UI_FOCUS_ITEM && layer->focus < view->item_count &&
        !xiaotai_ui_host_display(s->host)->touch;
    if (layer->changed & (XIAOTAI_CHANGED_IDENTITY | XIAOTAI_CHANGED_ACTIONS | XIAOTAI_CHANGED_TEXT |
                          (key_home ? XIAOTAI_CHANGED_FOCUS | XIAOTAI_CHANGED_ITEMS : 0))) {
        const char *text = key_home && !(view->text && view->text[0]) ? view->items[layer->focus].label : view->text;
        const lcd_box_t box = caption_box(s, view);
        out->caption_at = box;
        lv_obj_set_width(out->body, box.width);
        if (out->speaker != view->speaker) {
            out->speaker = view->speaker;
            const uint32_t color = view->speaker == XIAOTAI_SPEAKER_ASSISTANT ? LCD_CAPTION_AI :
                                   view->speaker == XIAOTAI_SPEAKER_USER ? LCD_CAPTION_USER : LCD_MUTED;
            lv_obj_set_style_text_color(out->body, lv_color_hex(color), 0);
            lv_obj_set_style_text_align(out->body,
                                       view->speaker == XIAOTAI_SPEAKER_NONE ? LV_TEXT_ALIGN_CENTER : LV_TEXT_ALIGN_LEFT, 0);
        }
        if (view->speaker != XIAOTAI_SPEAKER_NONE) {
            /* What is being said: from its beginning, a page at a time as the voice reaches it (its
             * first page on the bottom of the box, where a hint stands). */
            xiaotai_theme_lcd_caption_set(&out->caption, out->body, view->text, box.width, box.height,
                                          XIAOTAI_THEME_LCD_CAPTION_BOTTOM, view->duration_ms);
        } else {
            out->caption = (xiaotai_theme_lcd_caption_t){0};
            lcd_prose(s, out->body, text, box.width);
            lv_obj_align(out->body, LV_ALIGN_BOTTOM_MID, 0, 0);
        }
        const char *words = lv_label_get_text(out->body);
        out->view_words = words && words[0];
        /* A hint gives way to her words (a hint too long to keep does not); what is said does not. */
        const size_t hint_bytes = view->speaker == XIAOTAI_SPEAKER_NONE && text ? strlen(text) : 0U;
        out->view_said = out->view_words && (view->speaker != XIAOTAI_SPEAKER_NONE || hint_bytes >= sizeof(out->view_hint));
        if (out->view_said || !out->view_words) out->view_hint[0] = 0;
        else memcpy(out->view_hint, text, hint_bytes + 1U);
        /* The view's words, or none, take the place of hers. */
        out->own_words = out->own_hint = NULL;
        if (out->hint) lcd_text(out->hint, "");
        caption_ground(s, out, out->view_words);
    }
    if (out->desk) {
        lcd_visible(out->caption_panel, false);
    } else if (scene->clock_changed || (layer->changed & XIAOTAI_CHANGED_IDENTITY)) {
        update_clock(out, &scene->clock);
    }
}

int32_t lcd_simple_actions(lcd_state_t *s, lcd_layer_t *out, const xiaotai_view_t *view, uint8_t layer, int32_t height)
{
    size_t j = 0;
    const bool header_back = out->form != NULL;
    const size_t total = footer_actions(s, view, false, header_back);
    const int32_t width = layer == XIAOTAI_LAYER_OVERLAY ? 272 : lcd_canvas_units(out).width;
    for (uint16_t i = 0; i < XIAOTAI_VIEW_ACTIONS_MAX; ++i) {
        if (i >= view->action_count || !action_visible(&view->actions[i])) {
            lcd_visible(out->action[i].obj, false);
            continue;
        }
        const xiaotai_view_action_t *a = &view->actions[i];
        const char *symbol = a->role == XIAOTAI_ROLE_BACK && !a->icon ? LCD_ICON_BACK : lcd_icon(a->icon);
        if (!simple_footer(a, header_back)) {
            lcd_visible(out->action[i].obj, false);
            continue;
        }
        lcd_bind(&out->action[i], s, out->content, layer, XIAOTAI_UI_ELEMENT_ACTION, i);
        lcd_control_update(&out->action[i], lcd_scale(&out->unit, footer_box(s, j++, total, width, height)), a->label,
                           symbol, true, action_enabled(a), lcd_action_tone(a));
    }
    return footer_units_top(s, total, width, height);
}
