// SPDX-License-Identifier: MIT
#include <stdio.h>
#include <string.h>
#include "compact.h"
#include "xiaotai/port/mem.h"

/* Where an action goes. Pages: the back arrow and icons in the header, the
 * worded buttons along the foot. Home, conversation and clock: the
 * expression's button is the orb, icons sit in the corners (idle) or the top
 * row (talking), worded ones are round buttons along the foot. */
enum { SPOT_NONE = 0, SPOT_BACK, SPOT_HEADER, SPOT_FOOTER, SPOT_ORB, SPOT_TOP, SPOT_CORNER, SPOT_ROUND };

static bool swiped(const xiaotai_view_action_t *a)
{
    return a->trigger >= XIAOTAI_TRIGGER_SWIPE_LEFT && a->trigger <= XIAOTAI_TRIGGER_SWIPE_DOWN;
}

/* The conversation layout: a talk page, or the idle page while the assistant
 * listens, thinks or speaks there. */
static bool talking(const xiaotai_view_t *v)
{
    if (v->kind == XIAOTAI_VIEW_TALK) return true;
    return v->kind == XIAOTAI_VIEW_HOME && ((v->flags & XIAOTAI_VIEW_CONVERSATION) ||
                                            v->phase != XIAOTAI_TALK_IDLE || v->speaker != XIAOTAI_SPEAKER_NONE);
}

static bool home_like(xiaotai_view_kind_t kind)
{
    return kind == XIAOTAI_VIEW_HOME || kind == XIAOTAI_VIEW_TALK || kind == XIAOTAI_VIEW_CLOCK;
}

static int spot(const xiaotai_view_t *v, const xiaotai_view_action_t *a, uint8_t layer)
{
    const bool label = cp_some(a->label), glyph = cp_icon(a->icon) != NULL;
    const bool home = layer == XIAOTAI_LAYER_PAGE && (home_like(v->kind) || v->kind == XIAOTAI_VIEW_CALL);
    if (home && a->role == XIAOTAI_ROLE_PRIMARY && !label && !glyph && v->kind != XIAOTAI_VIEW_CALL) return SPOT_ORB;
    if (!label && !glyph) return SPOT_NONE;
    if (swiped(a) && !label) return SPOT_NONE;
    if (home) {
        if (v->kind == XIAOTAI_VIEW_CALL) return SPOT_ROUND;
        if (!label) return talking(v) || v->kind == XIAOTAI_VIEW_CLOCK ? SPOT_TOP : SPOT_CORNER;
        return SPOT_ROUND;
    }
    if (!label && layer == XIAOTAI_LAYER_PAGE)
        return a->role == XIAOTAI_ROLE_BACK || !strcmp(a->icon, XIAOTAI_ICON_BACK) ? SPOT_BACK : SPOT_HEADER;
    return SPOT_FOOTER;
}

/* What the widgets of a view depend on; another value rebuilds the layer
 * (keeping its scroll position), the same updates it in place. */
uint32_t cp_shape(const xiaotai_view_t *v, uint8_t layer)
{
    uint32_t h = 2166136261u;
#define MIX(x) (h = (h ^ (uint32_t)(x)) * 16777619u)
    MIX(v->kind);
    MIX(layer);
    MIX(talking(v));
    MIX(v->flags & (XIAOTAI_VIEW_GRID | XIAOTAI_VIEW_CONVERSATION | XIAOTAI_VIEW_CALENDAR | XIAOTAI_VIEW_QR |
                    XIAOTAI_VIEW_PERCENT));
    MIX(v->action_count);
    for (size_t i = 0; i < v->action_count; ++i) MIX(spot(v, &v->actions[i], layer));
    MIX(v->item_count);
    MIX(v->field_count);
    for (size_t i = 0; i < v->field_count; ++i) MIX(v->fields[i].kind);
    MIX(v->indicator_count);
    for (size_t i = 0; i < v->indicator_count; ++i) MIX(v->indicators[i].intent != NULL);
    MIX(cp_some(v->image));
#undef MIX
    return h;
}

static void place(lv_obj_t *obj, int32_t x, int32_t y, int32_t w, int32_t h)
{
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
}

static bool action_enabled(const xiaotai_view_action_t *a)
{
    return a->intent && !(a->state & (XIAOTAI_STATE_DISABLED | XIAOTAI_STATE_BUSY));
}

/* Words and look of every action, in place. */
static void actions_update(cp_layer_t *l, const xiaotai_view_t *v)
{
    for (size_t i = 0; i < v->action_count && i < XIAOTAI_VIEW_ACTIONS_MAX; ++i) {
        cp_ctl_t *c = &l->action[i];
        if (!c->obj) continue;
        const xiaotai_view_action_t *a = &v->actions[i];
        const bool hold = a->trigger == XIAOTAI_TRIGGER_HOLD && (a->state & XIAOTAI_STATE_HOLD_FROM_POINTER);
        if (hold != c->hold) {
            if (!hold) c->down = false;   /* the scene already cancelled the old binding */
            lv_obj_set_flag(c->obj, LV_OBJ_FLAG_PRESS_LOCK, !hold);
            c->hold = hold;
        }
        const int where = spot(v, a, l->index);
        const char *glyph = cp_icon(a->icon);
        int tone = cp_action_tone(a);
        /* The call shortcut of the idle page is green, like answering one. */
        if (where == SPOT_CORNER && a->icon && !strcmp(a->icon, XIAOTAI_ICON_PHONE)) tone = CP_TONE_POSITIVE;
        if (where == SPOT_ORB) {
            cp_enable(c->obj, action_enabled(a));
        } else if (c->badge) {
            cp_round_set(c, a->label, glyph, tone, action_enabled(a));
        } else {
            cp_button_set(c, where == SPOT_FOOTER ? a->label : NULL, glyph, tone, action_enabled(a));
            if (where == SPOT_FOOTER && cp_some(a->label) && glyph && l->index == XIAOTAI_LAYER_OVERLAY)
                cp_show(c->icon, false);   /* a dialog's buttons are words */
        }
        cp_show(c->obj, !(a->state & XIAOTAI_STATE_HIDDEN));
    }
}

static void indicators_update(cp_layer_t *l, const xiaotai_view_t *v)
{
    for (size_t i = 0; i < v->indicator_count && i < XIAOTAI_VIEW_INDICATORS_MAX; ++i) {
        cp_ctl_t *c = &l->indicator[i];
        if (!c->obj) continue;
        const xiaotai_view_indicator_t *in = &v->indicators[i];
        const bool wifi = in->icon && !strcmp(in->icon, XIAOTAI_ICON_WIFI);
        const char *glyph = wifi ? cp_wifi_icon(in->level) : cp_icon(in->icon);
        cp_text(c->label, glyph ? glyph : "");
        lv_obj_set_style_text_color(c->label, lv_color_hex(wifi && in->level < 0 ? CP_DESTRUCTIVE : CP_MUTED), 0);
        cp_show(c->obj, glyph != NULL);
    }
}

/* ----------------------------------------------------------- status row */

/* Title, state and the small marks along the top of the home pages. */
static void status_row(cp_layer_t *l, const xiaotai_view_t *v)
{
    cp_state_t *s = l->s;
    l->header = cp_obj(l->root, &s->st.header);
    place(l->header, 0, cp_px(s, 6), s->width, cp_px(s, 56));
    lv_obj_set_style_pad_left(l->header, cp_px(s, 26), 0);
    lv_obj_set_style_pad_right(l->header, cp_px(s, 22), 0);
    lv_obj_set_style_pad_column(l->header, cp_px(s, 8), 0);
    lv_obj_t *dot = cp_obj(l->header, &s->st.badge);
    lv_obj_set_size(dot, cp_px(s, 10), cp_px(s, 10));
    lv_obj_set_style_bg_color(dot, lv_color_hex(CP_ACCENT), 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    l->title = cp_label(l->header, &s->st.muted);
    lv_obj_set_style_text_color(l->title, lv_color_hex(CP_TEXT), 0);
    l->status = cp_label(l->header, &s->st.muted);
    lv_obj_set_flex_grow(l->status, 1);
    lv_label_set_long_mode(l->status, LV_LABEL_LONG_DOT);
    for (size_t i = 0; i < v->action_count && i < XIAOTAI_VIEW_ACTIONS_MAX; ++i) {
        if (spot(v, &v->actions[i], l->index) != SPOT_TOP) continue;
        lv_obj_t *b = cp_button(&l->action[i], l, l->header, (uint16_t)i, true);
        lv_obj_set_size(b, cp_px(s, 44), cp_px(s, 44));
        lv_obj_add_style(l->action[i].icon, &s->st.icon_small, 0);
    }
    for (size_t i = 0; i < v->indicator_count && i < XIAOTAI_VIEW_INDICATORS_MAX; ++i) {
        cp_ctl_t *c = &l->indicator[i];
        lv_obj_t *box = cp_obj(l->header, NULL);
        lv_obj_set_size(box, cp_px(s, 28), cp_px(s, 40));
        c->layer = l;
        c->obj = box;
        c->element = XIAOTAI_UI_ELEMENT_INDICATOR;
        c->index = (uint16_t)i;
        if (v->indicators[i].intent) cp_bind(c, l, box, XIAOTAI_UI_ELEMENT_INDICATOR, (uint16_t)i);
        c->label = cp_label(box, &s->st.icon_small);
        lv_obj_center(c->label);
    }
}

static void status_update(cp_layer_t *l, const xiaotai_view_t *v)
{
    cp_text(l->title, v->title);
    const char *state = cp_some(v->status) ? v->status : v->subtitle;
    char line[64] = "";
    if (cp_some(state)) (void)snprintf(line, sizeof(line), cp_some(v->title) ? "·  %s" : "%s", state);
    cp_text(l->status, line);
    indicators_update(l, v);
}

/* ------------------------------------------------------------ home pages */

static const char *const weekdays[] = {"日", "一", "二", "三", "四", "五", "六"};

static void clock_text(const xiaotai_ui_clock_t *clock, lv_obj_t *time, lv_obj_t *minutes, lv_obj_t *date)
{
    char text[32];
    if (minutes) {
        (void)snprintf(text, sizeof(text), clock->valid ? "%02u" : "--", (unsigned)clock->hour);
        cp_text(time, text);
        (void)snprintf(text, sizeof(text), clock->valid ? "%02u" : "--", (unsigned)clock->minute);
        cp_text(minutes, text);
    } else {
        (void)snprintf(text, sizeof(text), clock->valid ? "%02u:%02u" : "--:--", (unsigned)clock->hour,
                       (unsigned)clock->minute);
        cp_text(time, text);
    }
    lv_obj_set_style_text_color(time, lv_color_hex(clock->valid ? CP_TEXT : CP_FAINT), 0);
    if (!date) return;
    if (clock->valid) (void)snprintf(text, sizeof(text), "%u月%u日  星期%s", (unsigned)clock->month,
                                     (unsigned)clock->day, weekdays[clock->weekday % 7U]);
    else text[0] = '\0';
    cp_text(date, text);
}

/* The orb stands for the assistant: its colour says what it does, the face
 * on it how it feels (the kit's simple face, xiaotai/theme_lcd_simple_face.h),
 * its rings how loud the voice is. ink: the face's strokes. */
typedef struct { uint32_t top, bottom, ink; } orb_look_t;

static orb_look_t orb_look(const xiaotai_view_t *v, bool enabled)
{
    if (!enabled) return (orb_look_t){CP_CARD_HIGH, CP_CARD, CP_FAINT};
    if (talking(v)) {
        switch (v->phase) {
        case XIAOTAI_TALK_THINKING: return (orb_look_t){CP_THINKING, 0x6040c0, 0x180840};
        case XIAOTAI_TALK_SPEAKING: return (orb_look_t){CP_SPEAKING, 0x1888a0, 0x002820};
        case XIAOTAI_TALK_LISTENING: return (orb_look_t){CP_ACCENT, CP_ACCENT_DEEP, CP_ACCENT_INK};
        default: return (orb_look_t){0x3890c0, 0x184880, CP_ACCENT_INK};
        }
    }
    if (v->emotion && !strcmp(v->emotion, XIAOTAI_EMOTION_ERROR)) return (orb_look_t){CP_DESTRUCTIVE, 0x902020, 0x380808};
    return (orb_look_t){CP_ACCENT, CP_ACCENT_DEEP, CP_ACCENT_INK};
}

/* The cheeks and the tongue of the face. */
#define FACE_BLUSH 0xff7898

static void face_draw(lv_event_t *event)
{
    const cp_layer_t *l = lv_event_get_user_data(event);
    lv_area_t at;
    lv_obj_get_coords(l->orb, &at);
    const int32_t side = lv_area_get_width(&at);
    xiaotai_theme_lcd_simple_draw(lv_event_get_layer(event), at.x1 + side / 2, at.y1 + lv_area_get_height(&at) / 2,
                                  side, &l->face);
}

static void bottom_row(cp_layer_t *l, const xiaotai_view_t *v, bool talk)
{
    cp_state_t *s = l->s;
    size_t corners = 0, rounds = 0;
    for (size_t i = 0; i < v->action_count && i < XIAOTAI_VIEW_ACTIONS_MAX; ++i) {
        const int where = spot(v, &v->actions[i], l->index);
        corners += where == SPOT_CORNER;
        rounds += where == SPOT_ROUND;
    }
    if (!corners && !rounds) return;
    l->footer = cp_obj(l->root, NULL);
    lv_obj_set_size(l->footer, s->width - 2 * cp_px(s, 26), LV_SIZE_CONTENT);
    lv_obj_align(l->footer, LV_ALIGN_BOTTOM_MID, 0, -cp_px(s, 14));
    lv_obj_set_flex_flow(l->footer, LV_FLEX_FLOW_ROW);
    /* Two icons go to the corners, one to the right; worded buttons spread out. */
    lv_obj_set_flex_align(l->footer, rounds ? LV_FLEX_ALIGN_SPACE_EVENLY : corners == 1 ? LV_FLEX_ALIGN_END :
                          LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER);
    for (size_t i = 0; i < v->action_count && i < XIAOTAI_VIEW_ACTIONS_MAX; ++i) {
        const int where = spot(v, &v->actions[i], l->index);
        if (where == SPOT_CORNER) {
            lv_obj_t *b = cp_button(&l->action[i], l, l->footer, (uint16_t)i, true);
            lv_obj_set_size(b, cp_px(s, 68), cp_px(s, 68));
        } else if (where == SPOT_ROUND) {
            (void)cp_round(&l->action[i], l, l->footer, (uint16_t)i, cp_px(s, talk ? 72 : 68));
            if (!l->figure) continue;
            /* Over her dress the word under the circle needs a ground of its own. */
            lv_obj_t *word = l->action[i].label;
            lv_obj_set_style_bg_color(word, lv_color_hex(CP_BLACK), 0);
            lv_obj_set_style_bg_opa(word, LV_OPA_70, 0);
            lv_obj_set_style_radius(word, cp_px(s, 10), 0);
            lv_obj_set_style_pad_hor(word, cp_px(s, 8), 0);
            lv_obj_set_style_pad_ver(word, cp_px(s, 2), 0);
        }
    }
}

/* The character (an actor of the colour theme kit) in place of the orb: her
 * widget fills the page under everything else, a tap on her is the orb's
 * action, the time moves up into the status row and the words sit on a dark
 * ground over her. False when she has no widget for this page. */
static bool figure_build(cp_layer_t *l, const xiaotai_view_t *v, bool talk)
{
    cp_state_t *s = l->s;
    const xiaotai_theme_lcd_stage_t stage = {(uint16_t)s->width, (uint16_t)s->height, false};
    l->figure = s->actor->build(s->actor_state, l->root, &stage);
    if (!l->figure) return false;
    cp_show(l->figure, false);   /* until her first frame */
    const xiaotai_ui_rect_t area = s->actor->hit(s->actor_state);
    l->figure_tap = cp_obj(l->root, NULL);
    place(l->figure_tap, area.x, area.y, area.width, area.height);
    for (size_t i = 0; i < v->action_count && i < XIAOTAI_VIEW_ACTIONS_MAX; ++i) {
        if (spot(v, &v->actions[i], l->index) != SPOT_ORB) continue;
        cp_bind(&l->action[i], l, l->figure_tap, XIAOTAI_UI_ELEMENT_ACTION, (uint16_t)i);
        break;
    }
    status_row(l, v);
    if (!talk) {
        l->clock = cp_label(l->header, &s->st.muted);
        lv_obj_move_to_index(l->clock, 3);   /* after the dot, the title and the state */
    }
    l->note = cp_obj(l->root, NULL);
    if (talk) {
        /* Two whole lines of speech over her waist, above the buttons. */
        const int32_t two = 2 * lv_font_get_line_height(s->text) + cp_px(s, 12);
        place(l->note, cp_px(s, 14), cp_px(s, 332) - two, s->width - 2 * cp_px(s, 14), two);
    } else {
        /* The hint between the corner buttons. */
        const int32_t side = cp_px(s, 26) + cp_px(s, 68) + cp_px(s, 8), high = cp_px(s, 68);
        place(l->note, side, s->height - cp_px(s, 14) - high, s->width - 2 * side, high);
    }
    l->text = cp_label(l->note, talk ? &s->st.title : &s->st.muted);
    if (talk) lv_obj_set_width(l->text, lv_pct(100));
    else lv_obj_set_style_max_width(l->text, lv_pct(100), 0);
    lv_obj_set_style_text_align(l->text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_line_space(l->text, cp_px(s, 4), 0);
    lv_obj_set_style_bg_color(l->text, lv_color_hex(CP_BLACK), 0);
    lv_obj_set_style_radius(l->text, cp_px(s, 14), 0);
    lv_obj_set_style_pad_hor(l->text, cp_px(s, 12), 0);
    lv_obj_set_style_pad_ver(l->text, cp_px(s, 4), 0);
    bottom_row(l, v, talk);
    return true;
}

static void home_build(cp_layer_t *l, const xiaotai_view_t *v)
{
    cp_state_t *s = l->s;
    const bool talk = talking(v);
    if (s->actor && figure_build(l, v, talk)) return;
    status_row(l, v);
    if (!talk) {
        l->clock = cp_label(l->root, NULL);
        lv_obj_set_style_text_font(l->clock, s->digits_huge, 0);
        lv_obj_align(l->clock, LV_ALIGN_TOP_MID, 0, cp_px(s, 58));
        l->date = cp_label(l->root, &s->st.muted);
        lv_obj_align(l->date, LV_ALIGN_TOP_MID, 0, cp_px(s, 160));
    } else {
        /* Rings around the orb, the outer ones lighting up with the voice. */
        static const int16_t rings[3] = {156, 184, 212};
        for (int k = 2; k >= 0; --k) {
            l->ring[k] = cp_obj(l->root, &s->st.badge);
            const int32_t d = cp_px(s, rings[k]);
            lv_obj_set_size(l->ring[k], d, d);
            lv_obj_align(l->ring[k], LV_ALIGN_TOP_MID, 0, cp_px(s, 136) - d / 2);
            lv_obj_set_style_border_width(l->ring[k], cp_px(s, 2), 0);
        }
    }
    const int32_t d = cp_px(s, talk ? 128 : 124);
    l->orb = cp_obj(l->root, &s->st.badge);
    lv_obj_set_size(l->orb, d, d);
    lv_obj_align(l->orb, LV_ALIGN_TOP_MID, 0, talk ? cp_px(s, 136) - d / 2 : cp_px(s, 196));
    lv_obj_set_style_bg_opa(l->orb, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_grad_dir(l->orb, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_width(l->orb, cp_px(s, 7), 0);
    lv_obj_set_style_border_opa(l->orb, LV_OPA_30, 0);
    /* Its face is drawn with it: no objects of its own. */
    lv_obj_add_event_cb(l->orb, face_draw, LV_EVENT_DRAW_MAIN_END, l);
    for (size_t i = 0; i < v->action_count && i < XIAOTAI_VIEW_ACTIONS_MAX; ++i) {
        if (spot(v, &v->actions[i], l->index) != SPOT_ORB) continue;
        cp_bind(&l->action[i], l, l->orb, XIAOTAI_UI_ELEMENT_ACTION, (uint16_t)i);
        lv_obj_add_style(l->orb, &s->st.pressed, LV_STATE_PRESSED);
        break;
    }
    /* The words: a hint under the orb, or the conversation's caption. */
    l->note = cp_obj(l->root, NULL);
    /* Two whole lines of speech between the rings and the buttons. */
    const int32_t two = 2 * lv_font_get_line_height(s->text) + cp_px(s, 4);
    if (talk) place(l->note, cp_px(s, 18), cp_px(s, 328) - two, s->width - 2 * cp_px(s, 18), two);
    else place(l->note, cp_px(s, 24), cp_px(s, 330), s->width - 2 * cp_px(s, 24), cp_px(s, 44));
    l->text = cp_label(l->note, talk ? &s->st.title : &s->st.muted);
    lv_obj_set_width(l->text, lv_pct(100));
    lv_obj_set_style_text_align(l->text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_line_space(l->text, cp_px(s, 4), 0);
    bottom_row(l, v, talk);
}

static void caption_update(cp_layer_t *l, const xiaotai_view_t *v)
{
    cp_state_t *s = l->s;
    const bool talk = talking(v);
    const bool words = v->speaker != XIAOTAI_SPEAKER_NONE;
    const lv_font_t *font = talk && words ? s->text : s->small;
    lv_obj_set_style_text_font(l->text, font, 0);
    lv_obj_set_style_text_color(l->text, lv_color_hex(!words ? CP_MUTED :
        v->speaker == XIAOTAI_SPEAKER_USER ? CP_USER_WORDS : CP_TEXT), 0);
    /* A long sentence is read from its beginning, a page at a time at the
     * pace of the voice (xiaotai/theme_lcd_caption.h; the theme's tick turns
     * them): its time, when the view says it, shared out among its pages. */
    xiaotai_theme_lcd_caption_set(&l->caption, l->text, v->text, lv_obj_get_style_width(l->note, 0),
                                  lv_obj_get_style_height(l->note, 0),
                                  talk || l->figure ? XIAOTAI_THEME_LCD_CAPTION_MIDDLE : XIAOTAI_THEME_LCD_CAPTION_TOP,
                                  words ? v->duration_ms : 0U);
    /* Over her, words get a ground of their own, for as long as there are any. */
    if (l->figure) lv_obj_set_style_bg_opa(l->text, cp_some(v->text) ? LV_OPA_70 : LV_OPA_TRANSP, 0);
}

static void orb_update(cp_layer_t *l, const xiaotai_view_t *v)
{
    if (!l->orb) return;
    bool enabled = true;
    for (size_t i = 0; i < v->action_count && i < XIAOTAI_VIEW_ACTIONS_MAX; ++i)
        if (l->action[i].obj == l->orb) enabled = action_enabled(&v->actions[i]);
    if (v->emotion && !strcmp(v->emotion, XIAOTAI_EMOTION_OFFLINE)) enabled = false;
    const orb_look_t look = orb_look(v, enabled);
    lv_obj_set_style_bg_color(l->orb, lv_color_hex(look.top), 0);
    lv_obj_set_style_bg_grad_color(l->orb, lv_color_hex(look.bottom), 0);
    lv_obj_set_style_border_color(l->orb, lv_color_hex(look.top), 0);
    lv_obj_set_style_border_opa(l->orb, enabled ? LV_OPA_30 : LV_OPA_TRANSP, 0);
    /* The face follows the phase, then the emotion; speaking, its mouth the
     * voice. A blink (cp_pages_tick) is kept across the change. */
    l->face.look = xiaotai_theme_lcd_simple_look(v->emotion, v->phase);
    l->face.open = v->level > 3 ? 3 : v->level;
    l->face.ink = look.ink;
    l->face.blush = FACE_BLUSH;
    lv_obj_invalidate(l->orb);
    const int level = talking(v) ? (v->level > 3 ? 3 : v->level) : 0;
    for (int k = 0; k < 3; ++k) {
        if (!l->ring[k]) continue;
        lv_obj_set_style_border_color(l->ring[k], lv_color_hex(look.top), 0);
        lv_obj_set_style_border_opa(l->ring[k], (lv_opa_t)(k < level ? LV_OPA_70 - 15 * k : LV_OPA_10), 0);
    }
}

static void home_update(cp_layer_t *l, const xiaotai_ui_layer_t *layer, const xiaotai_ui_scene_t *scene, uint32_t changed)
{
    const xiaotai_view_t *v = &layer->view;
    if (changed & (XIAOTAI_CHANGED_TITLE | XIAOTAI_CHANGED_INDICATORS | XIAOTAI_CHANGED_ACTIONS)) status_update(l, v);
    if (l->clock && (changed || scene->clock_changed)) clock_text(&scene->clock, l->clock, NULL, l->date);
    if (changed & (XIAOTAI_CHANGED_EMOTION | XIAOTAI_CHANGED_ACTIONS)) orb_update(l, v);
    if (l->figure && (changed & XIAOTAI_CHANGED_EMOTION)) l->s->actor->set(l->s->actor_state, v, scene->now_ms);
    if (changed & (XIAOTAI_CHANGED_TEXT | XIAOTAI_CHANGED_EMOTION)) caption_update(l, v);
    if (changed & XIAOTAI_CHANGED_ACTIONS) actions_update(l, v);
}

/* A clock to leave standing: the hours over the minutes, large. */
static void clock_build(cp_layer_t *l, const xiaotai_view_t *v)
{
    cp_state_t *s = l->s;
    bool worded = false;
    for (size_t i = 0; i < v->action_count && i < XIAOTAI_VIEW_ACTIONS_MAX; ++i)
        worded |= spot(v, &v->actions[i], l->index) == SPOT_ROUND;
    status_row(l, v);
    l->date = cp_label(l->root, &s->st.title);
    lv_obj_set_style_text_color(l->date, lv_color_hex(CP_MUTED), 0);
    lv_obj_set_pos(l->date, cp_px(s, 28), cp_px(s, 62));
    l->clock = cp_label(l->root, NULL);
    if (worded) {
        lv_obj_set_style_text_font(l->clock, s->digits_huge, 0);
        lv_obj_align(l->clock, LV_ALIGN_TOP_MID, 0, cp_px(s, 120));
    } else {
        lv_obj_set_style_text_font(l->clock, s->digits_giant, 0);
        lv_obj_set_pos(l->clock, cp_px(s, 20), cp_px(s, 86));
        l->timer = cp_label(l->root, NULL);   /* the minutes */
        lv_obj_set_style_text_font(l->timer, s->digits_giant, 0);
        lv_obj_set_style_text_color(l->timer, lv_color_hex(CP_ACCENT), 0);
        lv_obj_set_pos(l->timer, cp_px(s, 20), cp_px(s, 86) + lv_font_get_line_height(s->digits_giant) - cp_px(s, 28));
    }
    l->note = cp_obj(l->root, NULL);
    place(l->note, cp_px(s, 28), s->height - cp_px(s, worded ? 168 : 64), s->width - 2 * cp_px(s, 28), cp_px(s, 48));
    l->text = cp_label(l->note, &s->st.muted);
    lv_obj_set_width(l->text, lv_pct(100));
    lv_label_set_long_mode(l->text, LV_LABEL_LONG_DOT);
    bottom_row(l, v, true);
}

static void clock_update(cp_layer_t *l, const xiaotai_ui_layer_t *layer, const xiaotai_ui_scene_t *scene, uint32_t changed)
{
    const xiaotai_view_t *v = &layer->view;
    if (changed & (XIAOTAI_CHANGED_TITLE | XIAOTAI_CHANGED_INDICATORS | XIAOTAI_CHANGED_ACTIONS)) status_update(l, v);
    if (changed || scene->clock_changed) clock_text(&scene->clock, l->clock, l->timer, l->date);
    if (changed & (XIAOTAI_CHANGED_TEXT | XIAOTAI_CHANGED_ITEMS | XIAOTAI_CHANGED_EMOTION)) {
        /* What comes next, or the conversation over the clock. */
        const char *line = v->text;
        char next[96];
        if ((v->flags & XIAOTAI_VIEW_CALENDAR) && !(v->flags & XIAOTAI_VIEW_CONVERSATION) && v->item_count) {
            const xiaotai_view_item_t *item = &v->items[0];
            (void)snprintf(next, sizeof(next), "%s%s%s", item->label ? item->label : "",
                           cp_some(item->detail) ? "  " : "", cp_some(item->detail) ? item->detail : "");
            line = next;
        }
        cp_text(l->text, line);
        lv_obj_set_style_text_color(l->text, lv_color_hex((v->flags & XIAOTAI_VIEW_CONVERSATION) &&
            v->speaker != XIAOTAI_SPEAKER_NONE ? CP_TEXT : CP_MUTED), 0);
    }
    if (changed & XIAOTAI_CHANGED_ACTIONS) actions_update(l, v);
}

/* ------------------------------------------------------------------ calls */

static void call_build(cp_layer_t *l, const xiaotai_view_t *v)
{
    cp_state_t *s = l->s;
    l->title = cp_label(l->root, &s->st.muted);
    lv_obj_align(l->title, LV_ALIGN_TOP_MID, 0, cp_px(s, 26));
    const int32_t d = cp_px(s, 112);
    l->ring[0] = cp_obj(l->root, &s->st.badge);
    lv_obj_set_size(l->ring[0], d + cp_px(s, 24), d + cp_px(s, 24));
    lv_obj_align(l->ring[0], LV_ALIGN_TOP_MID, 0, cp_px(s, 64));
    lv_obj_set_style_border_width(l->ring[0], cp_px(s, 2), 0);
    l->avatar = cp_obj(l->root, &s->st.badge);
    lv_obj_set_size(l->avatar, d, d);
    lv_obj_align(l->avatar, LV_ALIGN_TOP_MID, 0, cp_px(s, 76));
    lv_obj_set_style_bg_opa(l->avatar, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(l->avatar, lv_color_hex(0x285878), 0);
    lv_obj_set_style_bg_grad_color(l->avatar, lv_color_hex(CP_ACCENT_DIM), 0);
    lv_obj_set_style_bg_grad_dir(l->avatar, LV_GRAD_DIR_VER, 0);
    l->avatar_text = cp_label(l->avatar, &s->st.title);
    lv_obj_center(l->avatar_text);
    l->status = cp_label(l->root, &s->st.title);   /* the peer */
    /* One line: a dotted label only cuts when its height is fixed, else a long name wraps into the line below. */
    lv_obj_set_size(l->status, s->width - 2 * cp_px(s, 24), lv_font_get_line_height(s->text));
    lv_obj_set_style_text_align(l->status, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(l->status, LV_LABEL_LONG_DOT);
    lv_obj_align(l->status, LV_ALIGN_TOP_MID, 0, cp_px(s, 210));
    l->text = cp_label(l->root, &s->st.muted);
    lv_obj_set_width(l->text, s->width - 2 * cp_px(s, 24));
    lv_obj_set_style_text_align(l->text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(l->text, LV_ALIGN_TOP_MID, 0, cp_px(s, 248));
    l->timer = cp_label(l->root, NULL);
    lv_obj_set_style_text_font(l->timer, s->digits, 0);
    lv_obj_set_style_text_color(l->timer, lv_color_hex(CP_ACCENT), 0);
    lv_obj_align(l->timer, LV_ALIGN_TOP_MID, 0, cp_px(s, 272));
    bottom_row(l, v, true);
    if (l->footer) lv_obj_align(l->footer, LV_ALIGN_BOTTOM_MID, 0, -cp_px(s, 18));
}

/* The first character of a name, for the badge. */
static void initial(char *out, size_t size, const char *name)
{
    out[0] = '\0';
    if (!cp_some(name) || size < 5) return;
    const unsigned char lead = (unsigned char)name[0];
    size_t n = lead >= 0xf0 ? 4 : lead >= 0xe0 ? 3 : lead >= 0xc0 ? 2 : 1;
    for (size_t i = 1; i < n; ++i) if (!name[i]) n = i;
    memcpy(out, name, n);
    out[n] = '\0';
    if (n == 1 && out[0] >= 'a' && out[0] <= 'z') out[0] = (char)(out[0] - 'a' + 'A');
}

static void call_update(cp_layer_t *l, const xiaotai_ui_layer_t *layer, uint32_t changed)
{
    const xiaotai_view_t *v = &layer->view;
    if (changed & XIAOTAI_CHANGED_TITLE) {
        cp_text(l->title, v->title);
        cp_text(l->status, v->subtitle);
        char mark[8];
        initial(mark, sizeof(mark), v->subtitle);
        cp_text(l->avatar_text, mark);
    }
    if (changed & (XIAOTAI_CHANGED_TEXT | XIAOTAI_CHANGED_TITLE)) cp_text(l->text, v->text);
    if (changed & (XIAOTAI_CHANGED_TIMER | XIAOTAI_CHANGED_TEXT)) {
        char value[16] = "";
        if (v->timer_mode != XIAOTAI_TIMER_NONE) cp_duration(value, sizeof(value), layer->timer_s);
        cp_text(l->timer, value);
    }
    if (changed & (XIAOTAI_CHANGED_ACTIONS | XIAOTAI_CHANGED_EMOTION)) {
        /* Ringing: the ring around the badge is green; under way: the accent. */
        bool answer = false;
        for (size_t i = 0; i < v->action_count; ++i)
            answer |= v->actions[i].style == XIAOTAI_STYLE_POSITIVE && !(v->actions[i].state & XIAOTAI_STATE_HIDDEN);
        lv_obj_set_style_border_color(l->ring[0], lv_color_hex(answer ? CP_POSITIVE : CP_ACCENT), 0);
        lv_obj_set_style_border_opa(l->ring[0], v->timer_mode == XIAOTAI_TIMER_ELAPSED || answer ? LV_OPA_60 : LV_OPA_20, 0);
        actions_update(l, v);
    }
}

/* ----------------------------------------------------------- page frames */

/* The header (back, title, icons), the scrolling body and the footer of
 * worded buttons; a dialog is a card at the foot of the screen. */
void cp_frame(cp_layer_t *l, const xiaotai_view_t *v)
{
    cp_state_t *s = l->s;
    const bool overlay = l->index == XIAOTAI_LAYER_OVERLAY;
    if (overlay) {
        l->box = cp_obj(l->root, &s->st.sheet);
        lv_obj_align(l->box, LV_ALIGN_BOTTOM_MID, 0, -cp_px(s, 10));
        lv_obj_add_flag(l->box, LV_OBJ_FLAG_CLICKABLE);   /* a tap on the card is not one outside it */
    } else {
        l->box = cp_obj(l->root, &s->st.box);
    }
    l->header = cp_obj(l->box, &s->st.header);
    if (overlay) {
        lv_obj_set_height(l->header, cp_px(s, 60));
        lv_obj_set_style_pad_left(l->header, cp_px(s, 22), 0);
        lv_obj_set_style_pad_right(l->header, cp_px(s, 22), 0);
    }
    for (size_t i = 0; i < v->action_count && i < XIAOTAI_VIEW_ACTIONS_MAX; ++i)
        if (spot(v, &v->actions[i], l->index) == SPOT_BACK) (void)cp_button(&l->action[i], l, l->header, (uint16_t)i, true);
    l->title = cp_label(l->header, &s->st.title);
    lv_obj_set_flex_grow(l->title, 1);
    lv_label_set_long_mode(l->title, LV_LABEL_LONG_DOT);
    for (size_t i = 0; i < v->action_count && i < XIAOTAI_VIEW_ACTIONS_MAX; ++i)
        if (spot(v, &v->actions[i], l->index) == SPOT_HEADER) (void)cp_button(&l->action[i], l, l->header, (uint16_t)i, true);
    l->body = cp_obj(l->box, &s->st.body);
    lv_obj_add_flag(l->body, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(l->body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(l->body, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_add_style(l->body, &s->st.scrollbar, LV_PART_SCROLLBAR);
    if (overlay) {
        lv_obj_set_style_flex_grow(l->body, 0, 0);
        lv_obj_set_height(l->body, LV_SIZE_CONTENT);
        lv_obj_set_style_max_height(l->body, s->height - cp_px(s, 200), 0);
        lv_obj_set_style_pad_left(l->body, cp_px(s, 22), 0);
        lv_obj_set_style_pad_right(l->body, cp_px(s, 22), 0);
    }
    l->status = cp_label(l->body, &s->st.muted);
    lv_obj_set_width(l->status, lv_pct(100));
    size_t footer = 0;
    for (size_t i = 0; i < v->action_count && i < XIAOTAI_VIEW_ACTIONS_MAX; ++i)
        footer += spot(v, &v->actions[i], l->index) == SPOT_FOOTER;
    if (!footer) return;
    l->footer = cp_obj(l->box, &s->st.footer);
    if (overlay) {
        lv_obj_set_style_pad_left(l->footer, cp_px(s, 16), 0);
        lv_obj_set_style_pad_right(l->footer, cp_px(s, 16), 0);
        lv_obj_set_style_pad_bottom(l->footer, cp_px(s, 16), 0);
    }
    /* The main action on the right, under the thumb; back on the left. With
     * more than two the main one takes a row of its own at the foot. */
    for (int pass = 0; pass < 2; ++pass)
        for (size_t i = 0; i < v->action_count && i < XIAOTAI_VIEW_ACTIONS_MAX; ++i) {
            const xiaotai_view_action_t *a = &v->actions[i];
            if (spot(v, a, l->index) != SPOT_FOOTER || (a->role == XIAOTAI_ROLE_PRIMARY) != (pass == 1)) continue;
            lv_obj_t *b = cp_button(&l->action[i], l, l->footer, (uint16_t)i, false);
            if (pass == 1 && footer > 2) {
                lv_obj_set_style_flex_grow(b, 0, 0);   /* a growing button never wraps */
                lv_obj_set_width(b, lv_pct(100));
            }
        }
}

void cp_frame_update(cp_layer_t *l, const xiaotai_ui_layer_t *layer)
{
    const xiaotai_view_t *v = &layer->view;
    if (layer->changed & XIAOTAI_CHANGED_TITLE) {
        cp_text(l->title, v->title);
        /* A dialog without a title starts with its question. */
        if (l->index == XIAOTAI_LAYER_OVERLAY) cp_show(l->header, cp_some(v->title));
        const char *state = cp_some(v->status) ? v->status : v->kind == XIAOTAI_VIEW_CODE ? NULL : v->subtitle;
        cp_text(l->status, state);
        cp_show(l->status, cp_some(state));
    }
    if (layer->changed & XIAOTAI_CHANGED_ACTIONS) actions_update(l, v);
}

/* ------------------------------------------------------------------ lists */

void cp_rows_build(cp_layer_t *l, const xiaotai_view_t *v, bool grid)
{
    cp_state_t *s = l->s;
    if (grid) {
        lv_obj_set_style_flex_flow(l->body, LV_FLEX_FLOW_ROW_WRAP, 0);
        lv_obj_set_style_pad_column(l->body, cp_px(s, 8), 0);
    }
    l->empty = cp_label(l->body, &s->st.muted);
    lv_obj_set_width(l->empty, lv_pct(100));
    lv_obj_set_style_text_align(l->empty, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_pad_top(l->empty, cp_px(s, 40), 0);
    if (!v->item_count) return;
    const size_t count = v->item_count < XIAOTAI_VIEW_ITEMS_MAX ? v->item_count : XIAOTAI_VIEW_ITEMS_MAX;
    l->item = xiaotai_mem_calloc(XIAOTAI_MEM_BULK, count, sizeof(*l->item));
    if (!l->item) return;
    l->item_count = (uint16_t)count;
    for (size_t i = 0; i < count; ++i) {
        lv_obj_t *row = cp_row(&l->item[i], l, l->body, (uint16_t)i, grid);
        if (l->index == XIAOTAI_LAYER_OVERLAY) lv_obj_set_style_bg_color(row, lv_color_hex(CP_CARD_HIGH), 0);
    }
}

void cp_rows_update(cp_layer_t *l, const xiaotai_ui_layer_t *layer, bool grid)
{
    const xiaotai_view_t *v = &layer->view;
    if (l->empty && (layer->changed & (XIAOTAI_CHANGED_ITEMS | XIAOTAI_CHANGED_TEXT))) {
        /* No rows: the text says why. */
        const bool none = !v->item_count && cp_some(v->text);
        cp_text(l->empty, none ? v->text : "");
        cp_show(l->empty, none);
    }
    if (!(layer->changed & (XIAOTAI_CHANGED_ITEMS | XIAOTAI_CHANGED_FOCUS))) return;
    for (size_t i = 0; i < l->item_count && i < v->item_count; ++i) {
        const bool focused = layer->focus_kind == XIAOTAI_UI_FOCUS_ITEM && layer->focus == i;
        cp_row_set(&l->item[i], &v->items[i], focused, grid);
        if (focused && (layer->changed & XIAOTAI_CHANGED_FOCUS)) lv_obj_scroll_to_view(l->item[i].obj, LV_ANIM_OFF);
    }
}

/* ------------------------------------------------------- code, notice, progress */

static void code_build(cp_layer_t *l, const xiaotai_view_t *v)
{
    cp_state_t *s = l->s;
    lv_obj_set_style_flex_cross_place(l->body, LV_FLEX_ALIGN_CENTER, 0);
    lv_obj_set_style_pad_row(l->body, cp_px(s, 10), 0);
    l->plate = cp_obj(l->body, &s->st.card);
    lv_obj_set_style_bg_color(l->plate, lv_color_hex(CP_TEXT), 0);
    lv_obj_set_style_pad_all(l->plate, 0, 0);
    lv_obj_set_style_radius(l->plate, cp_px(s, 18), 0);
    lv_obj_set_layout(l->plate, LV_LAYOUT_NONE);
    l->picture = cp_image(l->plate);
    l->text = cp_label(l->body, NULL);
    lv_obj_set_width(l->text, lv_pct(100));
    lv_obj_set_style_text_align(l->text, LV_TEXT_ALIGN_CENTER, 0);
    l->note = cp_label(l->body, &s->st.title);   /* subtitle: where to enter it */
    lv_obj_set_width(l->note, lv_pct(100));
    lv_obj_set_style_text_font(l->note, s->small, 0);
    lv_obj_set_style_text_align(l->note, LV_TEXT_ALIGN_CENTER, 0);
    l->timer = cp_label(l->body, &s->st.title);
    lv_obj_set_style_text_color(l->timer, lv_color_hex(CP_MUTED), 0);
    cp_rows_build(l, v, false);
}

static void code_update(cp_layer_t *l, const xiaotai_ui_layer_t *layer)
{
    cp_state_t *s = l->s;
    const xiaotai_view_t *v = &layer->view;
    if (layer->changed & (XIAOTAI_CHANGED_TEXT | XIAOTAI_CHANGED_IMAGE | XIAOTAI_CHANGED_FLAGS | XIAOTAI_CHANGED_ACTIONS)) {
        const char *value = v->text ? v->text : "";
        /* Room for the code: what the header, the rows and the buttons leave. */
        int32_t side = s->height - cp_px(s, 80) - (l->footer ? cp_px(s, 100) : cp_px(s, 20)) -
                       (cp_some(v->subtitle) ? cp_px(s, 30) : 0) - (v->timer_mode ? cp_px(s, 40) : 0);
        if (side > s->width - 2 * cp_px(s, 40)) side = s->width - 2 * cp_px(s, 40);
        if (side < cp_px(s, 120)) side = cp_px(s, 120);
        const bool picture = cp_code_show(l, v->image, (v->flags & XIAOTAI_VIEW_QR) ? value : NULL, side);
        cp_show(l->plate, picture);
        const bool digits = !picture && *value && strspn(value, "0123456789") == strlen(value);
        lv_obj_set_style_text_font(l->text, digits ? s->digits_large : s->text, 0);
        lv_obj_set_style_text_color(l->text, lv_color_hex(digits ? CP_TEXT : CP_MUTED), 0);
        lv_obj_set_style_text_letter_space(l->text, digits ? cp_px(s, 6) : 0, 0);
        lv_obj_set_style_pad_top(l->text, digits ? cp_px(s, 10) : 0, 0);
        cp_text(l->text, picture ? "" : value);
        cp_show(l->text, !picture && *value);
    }
    if (layer->changed & XIAOTAI_CHANGED_TITLE) {
        cp_text(l->note, v->subtitle);
        cp_show(l->note, cp_some(v->subtitle));
    }
    if (layer->changed & (XIAOTAI_CHANGED_TIMER | XIAOTAI_CHANGED_TEXT)) {
        char value[16] = "";
        if (v->timer_mode != XIAOTAI_TIMER_NONE) cp_duration(value, sizeof(value), layer->timer_s);
        cp_text(l->timer, value);
        cp_show(l->timer, value[0] != '\0');
        lv_obj_set_style_text_color(l->timer, lv_color_hex(layer->timer_expired ? CP_DESTRUCTIVE : CP_MUTED), 0);
    }
    cp_rows_update(l, layer, false);
    if (l->empty) cp_show(l->empty, false);
}

static void notice_build(cp_layer_t *l, const xiaotai_view_t *v)
{
    cp_state_t *s = l->s;
    if (cp_some(v->image)) {
        l->plate = cp_obj(l->body, &s->st.card);
        lv_obj_set_style_bg_color(l->plate, lv_color_hex(CP_TEXT), 0);
        lv_obj_set_style_pad_all(l->plate, 0, 0);
        lv_obj_set_style_radius(l->plate, cp_px(s, 18), 0);
        lv_obj_set_layout(l->plate, LV_LAYOUT_NONE);
        /* The picture in the middle; full-width text and rows are not moved by it. */
        lv_obj_set_style_flex_cross_place(l->body, LV_FLEX_ALIGN_CENTER, 0);
        l->picture = cp_image(l->plate);
    }
    l->text = cp_label(l->body, &s->st.title);
    lv_obj_set_width(l->text, lv_pct(100));
    lv_obj_set_style_text_line_space(l->text, cp_px(s, 4), 0);
    cp_rows_build(l, v, false);
}

static void notice_update(cp_layer_t *l, const xiaotai_ui_layer_t *layer)
{
    cp_state_t *s = l->s;
    const xiaotai_view_t *v = &layer->view;
    const bool overlay = l->index == XIAOTAI_LAYER_OVERLAY;
    if (l->plate && (layer->changed & (XIAOTAI_CHANGED_IMAGE | XIAOTAI_CHANGED_FLAGS)))
        cp_show(l->plate, cp_code_show(l, v->image, NULL, s->width - 2 * cp_px(s, 60)));
    if (layer->changed & XIAOTAI_CHANGED_TEXT) {
        /* A sentence reads large; a page of text reads small. */
        const bool long_text = v->text && strlen(v->text) > 72;
        lv_obj_set_style_text_font(l->text, overlay || long_text ? s->small : s->text, 0);
        lv_obj_set_style_text_color(l->text, lv_color_hex(overlay ? CP_MUTED : CP_TEXT), 0);
        cp_text(l->text, v->text);
        cp_show(l->text, cp_some(v->text));
    }
    if (l->empty) cp_show(l->empty, false);
    cp_rows_update(l, layer, false);
    if (l->empty) cp_show(l->empty, false);
}

static void progress_build(cp_layer_t *l, const xiaotai_view_t *v)
{
    cp_state_t *s = l->s;
    (void)v;
    lv_obj_set_style_flex_cross_place(l->body, LV_FLEX_ALIGN_CENTER, 0);
    lv_obj_set_style_flex_main_place(l->body, LV_FLEX_ALIGN_CENTER, 0);
    lv_obj_set_style_pad_row(l->body, cp_px(s, 14), 0);
    const int32_t d = cp_px(s, l->index == XIAOTAI_LAYER_OVERLAY ? 96 : 132);
    l->arc = cp_arc(l->body);
    lv_obj_set_size(l->arc, d, d);
    lv_obj_remove_flag(l->arc, LV_OBJ_FLAG_CLICKABLE);
    lv_arc_set_bg_angles(l->arc, 0, 360);
    lv_arc_set_range(l->arc, 0, 100);
    lv_obj_set_style_arc_width(l->arc, cp_px(s, 10), LV_PART_MAIN);
    lv_obj_set_style_arc_color(l->arc, lv_color_hex(CP_CARD_HIGH), LV_PART_MAIN);
    lv_obj_set_style_arc_width(l->arc, cp_px(s, 10), LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(l->arc, lv_color_hex(CP_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(l->arc, true, LV_PART_INDICATOR);
    l->timer = cp_label(l->arc, &s->st.muted);   /* the percentage */
    lv_obj_center(l->timer);
    l->text = cp_label(l->body, &s->st.title);
    lv_obj_set_width(l->text, lv_pct(100));
    lv_obj_set_style_text_align(l->text, LV_TEXT_ALIGN_CENTER, 0);
}

static void progress_update(cp_layer_t *l, const xiaotai_ui_layer_t *layer)
{
    cp_state_t *s = l->s;
    const xiaotai_view_t *v = &layer->view;
    const bool percent = (v->flags & XIAOTAI_VIEW_PERCENT) != 0;
    if (layer->changed & (XIAOTAI_CHANGED_PROGRESS | XIAOTAI_CHANGED_FLAGS)) {
        char value[8] = "";
        if (percent) {
            const unsigned p = v->progress > 100 ? 100U : v->progress;
            (void)snprintf(value, sizeof(value), "%u%%", p);
            lv_arc_set_rotation(l->arc, 270);
            lv_arc_set_angles(l->arc, 0, p * 360U / 100U);
            lv_obj_set_style_text_font(l->timer, s->text, 0);
            lv_obj_set_style_text_color(l->timer, lv_color_hex(CP_TEXT), 0);
        } else {
            lv_arc_set_angles(l->arc, 0, 90);
        }
        cp_text(l->timer, value);
        l->spin = percent ? -1 : 0;
    }
    if (layer->changed & XIAOTAI_CHANGED_TEXT) {
        cp_text(l->text, v->text);
        cp_show(l->text, cp_some(v->text));
    }
}

uint32_t cp_pages_tick(cp_layer_t *l, uint32_t now_ms)
{
    if (!l || l->s->asleep) return 0;
    uint32_t next = 0;
    if (l->orb) {
        /* The face blinks: two small redraws every few seconds. */
        bool shut;
        next = xiaotai_theme_lcd_simple_blink(l->face.look, now_ms, &shut);
        if (shut != l->face.shut) {
            l->face.shut = shut;
            lv_obj_invalidate(l->orb);
        }
    }
    if (!l->arc || l->spin < 0) return next;
    /* Waiting without a measure: a quarter turns, ten steps a second. */
    if (now_ms - l->s->spun_ms >= 100U) {
        l->s->spun_ms = now_ms;
        l->spin = (l->spin + 30) % 360;
        lv_arc_set_rotation(l->arc, l->spin);
    }
    return next && next < 100U ? next : 100U;
}

/* --------------------------------------------------------------- dispatch */

void cp_build(cp_layer_t *l, const xiaotai_ui_layer_t *layer)
{
    const xiaotai_view_t *v = &layer->view;
    xiaotai_view_kind_t kind = v->kind;
    const bool overlay = l->index == XIAOTAI_LAYER_OVERLAY;
    if (kind == XIAOTAI_VIEW_CUSTOM || kind > XIAOTAI_VIEW_FORM) kind = XIAOTAI_VIEW_NOTICE;
    /* A dialog is always a card, whatever it asks. */
    if (overlay && (home_like(kind) || kind == XIAOTAI_VIEW_CALL)) kind = XIAOTAI_VIEW_NOTICE;
    l->built = (uint8_t)kind;
    switch (kind) {
    case XIAOTAI_VIEW_HOME:
    case XIAOTAI_VIEW_TALK: home_build(l, v); break;
    case XIAOTAI_VIEW_CLOCK: clock_build(l, v); break;
    case XIAOTAI_VIEW_CALL: call_build(l, v); break;
    case XIAOTAI_VIEW_LIST:
        cp_frame(l, v);
        cp_rows_build(l, v, (v->flags & XIAOTAI_VIEW_GRID) && !overlay);
        break;
    case XIAOTAI_VIEW_CODE:
        cp_frame(l, v);
        code_build(l, v);
        break;
    case XIAOTAI_VIEW_PROGRESS:
        cp_frame(l, v);
        progress_build(l, v);
        break;
    case XIAOTAI_VIEW_FORM:
        cp_frame(l, v);
        cp_form_build(l, v);
        break;
    default:
        cp_frame(l, v);
        notice_build(l, v);
        break;
    }
}

void cp_update(cp_layer_t *l, const xiaotai_ui_layer_t *layer, const xiaotai_ui_scene_t *scene)
{
    const uint32_t changed = layer->changed;
    switch (l->built) {
    case XIAOTAI_VIEW_HOME:
    case XIAOTAI_VIEW_TALK: home_update(l, layer, scene, changed); break;
    case XIAOTAI_VIEW_CLOCK: clock_update(l, layer, scene, changed); break;
    case XIAOTAI_VIEW_CALL: call_update(l, layer, changed); break;
    case XIAOTAI_VIEW_LIST:
        cp_frame_update(l, layer);
        cp_rows_update(l, layer, (layer->view.flags & XIAOTAI_VIEW_GRID) && l->index != XIAOTAI_LAYER_OVERLAY);
        break;
    case XIAOTAI_VIEW_CODE:
        cp_frame_update(l, layer);
        code_update(l, layer);
        break;
    case XIAOTAI_VIEW_PROGRESS:
        cp_frame_update(l, layer);
        progress_update(l, layer);
        break;
    case XIAOTAI_VIEW_FORM:
        cp_frame_update(l, layer);
        cp_form_update(l, layer);
        break;
    default:
        cp_frame_update(l, layer);
        notice_update(l, layer);
        break;
    }
}
