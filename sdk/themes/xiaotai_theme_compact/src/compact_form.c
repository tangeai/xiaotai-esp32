// SPDX-License-Identifier: MIT
/* Forms: every field a card of its own, its control as wide as a thumb.
 * A switch row toggles where it is touched; a stepper has two wide halves;
 * a choice opens its options as chips under it; digits are typed on a keypad
 * along the foot of the screen. A field never keeps a value by itself: it
 * reports, and shows what the application shows again. */
#include <string.h>
#include "compact.h"
#include "xiaotai/port/mem.h"
#include "../../xiaotai_theme_lcd_kit/assets/lcd_icons.h"

enum { INACTIVE = 0xff, KEYS = 12, KEY_BACKSPACE = 9, KEY_CONFIRM = 11 };

static const char *const key_text[KEYS] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", LCD_ICON_BACKSPACE, "0", LCD_ICON_CHECK,
};

typedef struct cp_form cp_form_t;

typedef struct {
    cp_form_t *form;
    lv_obj_t *card, *line, *name, *value, *track, *knob, *minus, *plus, *slider, *chips;
    uint8_t index, kind, flags, count;
    int32_t value_now, min, max, step;
    bool editable, dragging, open;
    char typed[XIAOTAI_VIEW_DIGITS_MAX + 1U];
    char authoritative[XIAOTAI_VIEW_DIGITS_MAX + 1U];
    char submitted[XIAOTAI_VIEW_DIGITS_MAX + 1U];
} field_t;

typedef struct {
    cp_form_t *form;
    lv_obj_t *obj;
    uint8_t number, element, index;
    bool down;
} pad_key_t;

struct cp_form {
    cp_layer_t *l;
    field_t field[XIAOTAI_VIEW_FIELDS_MAX];
    pad_key_t key[KEYS];
    lv_obj_t *digits_row, *pad;
    uint8_t count, selected, primary;
    bool keypad, can_submit, primary_allowed, dirty;
};

static bool unrestricted(uint8_t state)
{
    return !(state & (XIAOTAI_STATE_BUSY | XIAOTAI_STATE_DISABLED | XIAOTAI_STATE_HIDDEN));
}

static int32_t clamp(int64_t value, int32_t low, int32_t high)
{
    return value < low ? low : value > high ? high : (int32_t)value;
}

static void report(const field_t *f, xiaotai_ui_input_t input, int32_t value, const char *text)
{
    const cp_layer_t *l = f->form->l;
    xiaotai_ui_host_input(l->s->host, l->index, XIAOTAI_UI_ELEMENT_FIELD, f->index, input, value, text);
}

/* Something the form shows changed without a new view: draw it again. */
static void redraw(cp_form_t *form)
{
    form->dirty = true;
    xiaotai_ui_host_invalidate(form->l->s->host);
}

bool cp_form_dirty(const cp_layer_t *l) { return l->form && l->form->dirty; }

/* ------------------------------------------------------------------ events */

static bool press_release(const field_t *f, lv_event_code_t code)
{
    if (code == LV_EVENT_PRESSED) { report(f, XIAOTAI_UI_INPUT_PRESS, 0, NULL); return true; }
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) { report(f, XIAOTAI_UI_INPUT_RELEASE, 0, NULL); return true; }
    return false;
}

static void switch_event(lv_event_t *event)
{
    field_t *f = lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (!f->editable || press_release(f, code)) return;
    if (code == LV_EVENT_CLICKED) report(f, XIAOTAI_UI_INPUT_COMMIT, f->value_now ? 0 : 1, NULL);
}

static void step_event(lv_event_t *event)
{
    field_t *f = lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (!f->editable || press_release(f, code) || code != LV_EVENT_CLICKED) return;
    const bool up = lv_event_get_current_target_obj(event) == f->plus;
    const int32_t next = clamp((int64_t)f->value_now + (up ? f->step : -f->step), f->min, f->max);
    if (next != f->value_now) report(f, XIAOTAI_UI_INPUT_COMMIT, next, NULL);
}

static void slider_event(lv_event_t *event)
{
    field_t *f = lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (!f->editable) return;
    if (code == LV_EVENT_PRESSED) {
        f->dragging = true;
        report(f, XIAOTAI_UI_INPUT_PRESS, 0, NULL);
    } else if (code == LV_EVENT_VALUE_CHANGED) {
        if (f->dragging && (f->flags & XIAOTAI_FIELD_LIVE))
            report(f, XIAOTAI_UI_INPUT_CHANGE, lv_slider_get_value(f->slider), NULL);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (f->dragging) {
            f->dragging = false;
            if (code == LV_EVENT_RELEASED) report(f, XIAOTAI_UI_INPUT_COMMIT, lv_slider_get_value(f->slider), NULL);
            /* Until the application shows what it accepted. */
            lv_slider_set_value(f->slider, f->value_now, LV_ANIM_OFF);
        }
        report(f, XIAOTAI_UI_INPUT_RELEASE, 0, NULL);
    }
}

static void choice_event(lv_event_t *event)
{
    field_t *f = lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (!f->editable || press_release(f, code) || code != LV_EVENT_CLICKED) return;
    f->open = !f->open;
    redraw(f->form);
}

static void chip_event(lv_event_t *event)
{
    field_t *f = lv_event_get_user_data(event);
    if (lv_event_get_code(event) != LV_EVENT_CLICKED || !f->editable) return;
    lv_obj_t *chip = lv_event_get_current_target_obj(event);
    const int32_t index = (int32_t)lv_obj_get_index(chip);
    if (index != f->value_now) report(f, XIAOTAI_UI_INPUT_COMMIT, index, NULL);
    else if (f->flags & XIAOTAI_FIELD_CONFIRM_CURRENT) report(f, XIAOTAI_UI_INPUT_CONFIRM_CHOICE, index, NULL);
    f->open = false;
    redraw(f->form);
}

static bool exact_digits(const char *digits, unsigned count)
{
    return count && strlen(digits) == count && strspn(digits, "0123456789") == count;
}

static bool admitted(const field_t *f, const char *digits)
{
    return f->count && (((f->flags & XIAOTAI_FIELD_ALLOW_EMPTY) && !*digits) || exact_digits(digits, f->count));
}

static void show_digits(field_t *f)
{
    char text[2 * XIAOTAI_VIEW_DIGITS_MAX + 1U];
    size_t n = 0;
    const size_t typed = strlen(f->typed);
    const bool selected = f->form->selected == f->index;
    for (size_t i = 0; i < f->count && n + 1U < sizeof(text); ++i) {
        /* Masked: only the digit just typed is readable. */
        if (i < typed) text[n++] = (f->flags & XIAOTAI_FIELD_MASKED) && !(selected && i + 1U == typed) ? '*' : f->typed[i];
        else text[n++] = '_';
    }
    text[n] = '\0';
    cp_text(f->value, text);
    lv_obj_set_style_text_color(f->value, lv_color_hex(typed ? CP_TEXT : CP_FAINT), 0);
}

static void sync_keypad(cp_form_t *form)
{
    bool submit = form->primary != INACTIVE && form->primary_allowed;
    for (size_t i = 0; i < form->count; ++i) {
        const field_t *f = &form->field[i];
        if (f->kind == XIAOTAI_FIELD_DIGITS) submit &= admitted(f, f->typed);
    }
    form->can_submit = submit;
    for (size_t i = 0; i < KEYS; ++i) {
        lv_obj_t *key = form->key[i].obj;
        if (!key) continue;
        const bool on = i == KEY_CONFIRM ? submit : form->selected != INACTIVE;
        cp_enable(key, on);
        if (i == KEY_CONFIRM) {
            lv_obj_set_style_bg_color(key, lv_color_hex(on ? CP_ACCENT : CP_CARD), 0);
            lv_obj_set_style_text_color(key, lv_color_hex(on ? CP_ACCENT_INK : CP_FAINT), 0);
        } else {
            lv_obj_set_style_text_color(key, lv_color_hex(on ? CP_TEXT : CP_FAINT), 0);
        }
    }
    for (size_t i = 0; i < form->count; ++i) {
        field_t *f = &form->field[i];
        if (f->kind != XIAOTAI_FIELD_DIGITS) continue;
        lv_obj_set_state(f->card, LV_STATE_CHECKED, form->selected == i);
        show_digits(f);
    }
}

static void digits_event(lv_event_t *event)
{
    field_t *f = lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (!f->editable || press_release(f, code) || code != LV_EVENT_CLICKED) return;
    f->form->selected = f->index;
    sync_keypad(f->form);
}

static void key_event(lv_event_t *event)
{
    pad_key_t *key = lv_event_get_user_data(event);
    cp_form_t *form = key->form;
    const cp_layer_t *l = form->l;
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST || code == LV_EVENT_DELETE) {
        if (key->down) {
            key->down = false;
            xiaotai_ui_host_input(l->s->host, l->index, key->element, key->index, XIAOTAI_UI_INPUT_RELEASE, 0, NULL);
        }
        if (code == LV_EVENT_DELETE) key->obj = NULL;
        return;
    }
    if (code == LV_EVENT_PRESSED) {
        key->element = key->number == KEY_CONFIRM ? XIAOTAI_UI_ELEMENT_ACTION : XIAOTAI_UI_ELEMENT_FIELD;
        key->index = key->number == KEY_CONFIRM ? form->primary : form->selected;
        if (key->index == INACTIVE) return;
        key->down = true;
        xiaotai_ui_host_input(l->s->host, l->index, key->element, key->index, XIAOTAI_UI_INPUT_PRESS, 0, NULL);
        return;
    }
    if (code != LV_EVENT_CLICKED) return;
    if (key->number == KEY_CONFIRM) {
        if (form->can_submit)
            xiaotai_ui_host_input(l->s->host, l->index, XIAOTAI_UI_ELEMENT_ACTION, form->primary, XIAOTAI_UI_INPUT_TAP, 0, NULL);
        return;
    }
    if (form->selected == INACTIVE) return;
    field_t *f = &form->field[form->selected];
    if (!f->editable) return;
    const size_t typed = strlen(f->typed);
    if (key->number == KEY_BACKSPACE) {
        if (typed) f->typed[typed - 1U] = '\0';
    } else if (typed < f->count) {
        f->typed[typed] = key_text[key->number][0];
        f->typed[typed + 1U] = '\0';
    }
    if (admitted(f, f->typed) && strcmp(f->submitted, f->typed)) {
        report(f, XIAOTAI_UI_INPUT_COMMIT, 0, f->typed);
        memcpy(f->submitted, f->typed, sizeof(f->submitted));
    }
    /* A full field hands over to the next empty one. */
    if (strlen(f->typed) == f->count)
        for (size_t i = 0; i < form->count; ++i)
            if (form->field[i].kind == XIAOTAI_FIELD_DIGITS && form->field[i].editable && !form->field[i].typed[0]) {
                form->selected = (uint8_t)i;
                break;
            }
    sync_keypad(form);
}

/* ------------------------------------------------------------------- build */

/* A card with the name on the left and the value on the right. */
static void name_line(field_t *f, lv_obj_t *parent, bool value)
{
    cp_state_t *s = f->form->l->s;
    f->line = cp_obj(parent, NULL);
    lv_obj_set_size(f->line, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(f->line, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(f->line, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(f->line, cp_px(s, 10), 0);
    f->name = cp_label(f->line, &s->st.title);
    lv_obj_set_flex_grow(f->name, 1);
    lv_label_set_long_mode(f->name, LV_LABEL_LONG_DOT);
    if (!value) return;
    f->value = cp_label(f->line, &s->st.title);
    lv_obj_set_style_text_color(f->value, lv_color_hex(CP_ACCENT), 0);
}

static lv_obj_t *field_card(field_t *f, lv_obj_t *parent, lv_event_cb_t cb)
{
    cp_state_t *s = f->form->l->s;
    f->card = cp_obj(parent, &s->st.card);
    lv_obj_add_style(f->card, &s->st.focus, LV_STATE_USER_1);
    lv_obj_add_style(f->card, &s->st.row_on, LV_STATE_CHECKED);
    if (f->form->l->index == XIAOTAI_LAYER_OVERLAY) lv_obj_set_style_bg_color(f->card, lv_color_hex(CP_CARD_HIGH), 0);
    if (cb) {
        lv_obj_add_flag(f->card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_style(f->card, &f->form->l->s->st.pressed, LV_STATE_PRESSED);
        lv_obj_add_event_cb(f->card, cb, LV_EVENT_ALL, f);
    }
    return f->card;
}

static lv_obj_t *step_button(field_t *f, lv_obj_t *parent, const char *glyph)
{
    cp_state_t *s = f->form->l->s;
    lv_obj_t *b = cp_obj(parent, &s->st.button);
    lv_obj_set_height(b, cp_px(s, 56));
    lv_obj_add_style(b, &s->st.tone[CP_TONE_NEUTRAL], 0);
    lv_obj_add_style(b, &s->st.tone_down[CP_TONE_NEUTRAL], LV_STATE_PRESSED);
    lv_obj_add_style(b, &s->st.disabled, LV_STATE_DISABLED);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(b, step_event, LV_EVENT_ALL, f);
    /* On a dialog's raised card the halves stand out one step further. */
    if (f->form->l->index == XIAOTAI_LAYER_OVERLAY) lv_obj_set_style_bg_color(b, lv_color_hex(CP_PRESSED), 0);
    cp_draw_glyph(b, glyph, s->icons);
    return b;
}

static void build_field(cp_form_t *form, field_t *f, const xiaotai_view_field_t *view)
{
    cp_layer_t *l = form->l;
    cp_state_t *s = l->s;
    switch (f->kind) {
    case XIAOTAI_FIELD_SWITCH: {
        lv_obj_t *card = field_card(f, l->body, switch_event);
        lv_obj_set_style_flex_flow(card, LV_FLEX_FLOW_ROW, 0);
        lv_obj_set_style_flex_cross_place(card, LV_FLEX_ALIGN_CENTER, 0);
        lv_obj_set_height(card, cp_px(s, 84));
        f->name = cp_label(card, &s->st.title);
        lv_obj_set_flex_grow(f->name, 1);
        lv_label_set_long_mode(f->name, LV_LABEL_LONG_DOT);
        f->track = cp_obj(card, &s->st.badge);
        lv_obj_set_size(f->track, cp_px(s, 66), cp_px(s, 40));
        lv_obj_set_style_bg_opa(f->track, LV_OPA_COVER, 0);
        f->knob = cp_obj(f->track, &s->st.badge);
        lv_obj_set_size(f->knob, cp_px(s, 32), cp_px(s, 32));
        lv_obj_set_style_bg_color(f->knob, lv_color_hex(CP_TEXT), 0);
        lv_obj_set_style_bg_opa(f->knob, LV_OPA_COVER, 0);
        break;
    }
    case XIAOTAI_FIELD_STEPPER: {
        lv_obj_t *card = field_card(f, l->body, NULL);
        lv_obj_set_style_pad_row(card, cp_px(s, 12), 0);
        name_line(f, card, true);
        lv_obj_t *pair = cp_obj(card, NULL);
        lv_obj_set_size(pair, lv_pct(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(pair, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(pair, cp_px(s, 10), 0);
        f->minus = step_button(f, pair, LCD_ICON_MINUS);
        f->plus = step_button(f, pair, LCD_ICON_PLUS);
        break;
    }
    case XIAOTAI_FIELD_SLIDER: {
        lv_obj_t *card = field_card(f, l->body, NULL);
        lv_obj_set_style_pad_row(card, cp_px(s, 18), 0);
        lv_obj_set_style_pad_bottom(card, cp_px(s, 24), 0);
        name_line(f, card, true);
        f->slider = cp_slider(card);
        lv_obj_set_size(f->slider, lv_pct(100), cp_px(s, 10));
        lv_obj_add_style(f->slider, &s->st.track, LV_PART_MAIN);
        lv_obj_add_style(f->slider, &s->st.indicator, LV_PART_INDICATOR);
        lv_obj_add_style(f->slider, &s->st.knob, LV_PART_KNOB);
        lv_obj_set_ext_click_area(f->slider, cp_px(s, 18));
        lv_obj_add_event_cb(f->slider, slider_event, LV_EVENT_ALL, f);
        break;
    }
    case XIAOTAI_FIELD_CHOICE: {
        lv_obj_t *card = field_card(f, l->body, choice_event);
        lv_obj_set_style_pad_row(card, cp_px(s, 12), 0);
        name_line(f, card, true);
        lv_obj_t *mark = cp_label(f->line, &s->st.icon_small);
        lv_obj_set_style_text_color(mark, lv_color_hex(CP_FAINT), 0);
        lv_label_set_text_static(mark, LCD_ICON_DOWN);
        break;
    }
    case XIAOTAI_FIELD_DIGITS: {
        if (!form->digits_row) {
            form->digits_row = cp_obj(l->body, NULL);
            lv_obj_set_size(form->digits_row, lv_pct(100), LV_SIZE_CONTENT);
            lv_obj_set_flex_flow(form->digits_row, LV_FLEX_FLOW_ROW);
            lv_obj_set_style_pad_column(form->digits_row, cp_px(s, 8), 0);
        }
        lv_obj_t *card = field_card(f, form->digits_row, digits_event);
        lv_obj_set_width(card, LV_SIZE_CONTENT);
        lv_obj_set_flex_grow(card, 1);
        lv_obj_set_style_pad_all(card, cp_px(s, 12), 0);
        lv_obj_set_style_pad_row(card, cp_px(s, 2), 0);
        f->name = cp_label(card, &s->st.muted);
        f->value = cp_label(card, &s->st.title);
        lv_obj_set_style_text_letter_space(f->value, cp_px(s, 4), 0);
        break;
    }
    default: {   /* TEXT and anything newer: a name over its value */
        lv_obj_t *card = field_card(f, l->body, NULL);
        f->name = cp_label(card, &s->st.muted);
        f->value = cp_label(card, &s->st.title);
        lv_obj_set_width(f->value, lv_pct(100));
        break;
    }
    }
    (void)view;
}

static void build_keypad(cp_form_t *form)
{
    cp_layer_t *l = form->l;
    cp_state_t *s = l->s;
    form->pad = cp_obj(l->box, NULL);
    lv_obj_move_to_index(form->pad, (int32_t)lv_obj_get_index(l->body) + 1);
    lv_obj_set_size(form->pad, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(form->pad, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_left(form->pad, cp_px(s, 14), 0);
    lv_obj_set_style_pad_right(form->pad, cp_px(s, 14), 0);
    lv_obj_set_style_pad_bottom(form->pad, cp_px(s, 14), 0);
    lv_obj_set_style_pad_row(form->pad, cp_px(s, 8), 0);
    lv_obj_set_style_pad_column(form->pad, cp_px(s, 8), 0);
    /* Four rows under the fields: 1 2 3 / 4 5 6 / 7 8 9 / erase 0 confirm. */
    const int32_t height = (s->height - cp_px(s, 80) - cp_px(s, 100) - cp_px(s, 14) - 3 * cp_px(s, 8)) / 4;
    for (uint8_t i = 0; i < KEYS; ++i) {
        pad_key_t *key = &form->key[i];
        key->form = form;
        key->number = i;
        key->obj = cp_obj(form->pad, &s->st.key);
        lv_obj_set_height(key->obj, height);
        lv_obj_add_flag(key->obj, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_style(key->obj, &s->st.pressed, LV_STATE_PRESSED);
        cp_draw_glyph(key->obj, key_text[i], i == KEY_BACKSPACE || i == KEY_CONFIRM ? s->icons : s->text);
        lv_obj_add_event_cb(key->obj, key_event, LV_EVENT_ALL, key);
    }
}

void cp_form_build(cp_layer_t *l, const xiaotai_view_t *v)
{
    cp_form_t *form = xiaotai_mem_calloc(XIAOTAI_MEM_BULK, 1, sizeof(*form));
    if (!form) return;
    l->form = form;
    form->l = l;
    form->selected = form->primary = INACTIVE;
    form->count = (uint8_t)(v->field_count < XIAOTAI_VIEW_FIELDS_MAX ? v->field_count : XIAOTAI_VIEW_FIELDS_MAX);
    for (uint8_t i = 0; i < form->count; ++i) {
        field_t *f = &form->field[i];
        f->form = form;
        f->index = i;
        f->kind = v->fields[i].kind;
        form->keypad |= f->kind == XIAOTAI_FIELD_DIGITS;
        build_field(form, f, &v->fields[i]);
    }
    cp_rows_build(l, v, false);
    if (form->keypad) build_keypad(form);
}

/* ------------------------------------------------------------------ update */

static void numeric(field_t *f, const xiaotai_view_field_t *view)
{
    char text[32];
    lv_snprintf(text, sizeof(text), "%ld%s", (long)f->value_now, view->text ? view->text : "");
    cp_text(f->value, text);
}

static void chips_update(field_t *f, const xiaotai_view_field_t *view)
{
    cp_state_t *s = f->form->l->s;
    const bool open = f->open && f->editable && view->options && view->option_count;
    if (!open) {
        if (f->chips) lv_obj_delete(f->chips);
        f->chips = NULL;
        return;
    }
    if (!f->chips) {
        f->chips = cp_obj(f->card, NULL);
        lv_obj_set_size(f->chips, lv_pct(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(f->chips, LV_FLEX_FLOW_ROW_WRAP);
        lv_obj_set_style_pad_row(f->chips, cp_px(s, 8), 0);
        lv_obj_set_style_pad_column(f->chips, cp_px(s, 8), 0);
    }
    const size_t count = view->option_count < XIAOTAI_VIEW_OPTIONS_MAX ? view->option_count : XIAOTAI_VIEW_OPTIONS_MAX;
    while (lv_obj_get_child_count(f->chips) > count) lv_obj_delete(lv_obj_get_child(f->chips, -1));
    while (lv_obj_get_child_count(f->chips) < count) {
        lv_obj_t *chip = cp_obj(f->chips, &s->st.chip);
        lv_obj_add_style(chip, &s->st.chip_on, LV_STATE_CHECKED);
        lv_obj_add_style(chip, &s->st.pressed, LV_STATE_PRESSED);
        lv_obj_add_flag(chip, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(chip, chip_event, LV_EVENT_CLICKED, f);
        (void)cp_label(chip, NULL);
    }
    for (size_t i = 0; i < count; ++i) {
        lv_obj_t *chip = lv_obj_get_child(f->chips, (int32_t)i);
        cp_text(lv_obj_get_child(chip, 0), view->options[i]);
        lv_obj_set_state(chip, LV_STATE_CHECKED, (int32_t)i == f->value_now);
    }
}

static void update_field(field_t *f, const xiaotai_view_field_t *view, bool focused)
{
    f->editable = unrestricted(view->state) && cp_some(view->intent);
    if (!f->editable) f->dragging = false;
    f->flags = view->flags;
    f->min = view->min;
    f->max = view->max >= view->min ? view->max : view->min;
    f->value_now = clamp(view->value, f->min, f->max);
    f->step = view->step > 0 ? view->step : 1;
    cp_show(f->card, !(view->state & XIAOTAI_STATE_HIDDEN));
    lv_obj_set_state(f->card, LV_STATE_USER_1, focused);
    cp_text(f->name, view->label);
    lv_obj_set_style_text_color(f->name, lv_color_hex(!unrestricted(view->state) ? CP_FAINT :
        f->kind == XIAOTAI_FIELD_TEXT || f->kind == XIAOTAI_FIELD_DIGITS ? CP_MUTED : CP_TEXT), 0);
    switch (f->kind) {
    case XIAOTAI_FIELD_SWITCH: {
        const bool on = view->value != 0;
        f->value_now = on;
        lv_obj_set_style_bg_color(f->track, lv_color_hex(on ? CP_ACCENT : CP_PRESSED), 0);
        lv_obj_align(f->knob, on ? LV_ALIGN_RIGHT_MID : LV_ALIGN_LEFT_MID, on ? -f->form->l->s->unit * 4 / 256 :
                     f->form->l->s->unit * 4 / 256, 0);
        lv_obj_set_style_bg_opa(f->track, f->editable ? LV_OPA_COVER : LV_OPA_40, 0);
        if (f->editable) lv_obj_add_flag(f->card, LV_OBJ_FLAG_CLICKABLE);
        else lv_obj_remove_flag(f->card, LV_OBJ_FLAG_CLICKABLE);
        break;
    }
    case XIAOTAI_FIELD_STEPPER:
        numeric(f, view);
        cp_enable(f->minus, f->editable && f->value_now > f->min);
        cp_enable(f->plus, f->editable && f->value_now < f->max);
        lv_obj_set_style_text_color(f->minus, lv_color_hex(f->editable && f->value_now > f->min ? CP_TEXT : CP_FAINT), 0);
        lv_obj_set_style_text_color(f->plus, lv_color_hex(f->editable && f->value_now < f->max ? CP_TEXT : CP_FAINT), 0);
        break;
    case XIAOTAI_FIELD_SLIDER:
        numeric(f, view);
        lv_slider_set_range(f->slider, f->min, f->max);
        if (!f->dragging) lv_slider_set_value(f->slider, f->value_now, LV_ANIM_OFF);
        cp_enable(f->slider, f->editable);
        break;
    case XIAOTAI_FIELD_CHOICE: {
        f->value_now = view->value >= 0 && (size_t)view->value < view->option_count ? view->value : 0;
        if (!view->options || !view->option_count) f->editable = false;
        cp_text(f->value, f->editable || view->options ? (view->option_count > (size_t)f->value_now ?
                view->options[f->value_now] : NULL) : NULL);
        lv_obj_set_style_text_color(f->value, lv_color_hex(f->editable ? CP_ACCENT : CP_FAINT), 0);
        if (f->editable) lv_obj_add_flag(f->card, LV_OBJ_FLAG_CLICKABLE);
        else lv_obj_remove_flag(f->card, LV_OBJ_FLAG_CLICKABLE);
        chips_update(f, view);
        break;
    }
    case XIAOTAI_FIELD_DIGITS: {
        const uint8_t count = view->max > 0 && view->max <= (int32_t)XIAOTAI_VIEW_DIGITS_MAX ? (uint8_t)view->max : 0;
        const char *accepted = exact_digits(view->text ? view->text : "", count) ? view->text : "";
        if (f->count != count || strcmp(f->authoritative, accepted)) {
            memcpy(f->authoritative, accepted, strlen(accepted) + 1U);
            memcpy(f->submitted, accepted, strlen(accepted) + 1U);
            memcpy(f->typed, accepted, strlen(accepted) + 1U);
        }
        f->count = count;
        f->editable &= count != 0;
        break;
    }
    default:
        cp_text(f->value, view->text);
        break;
    }
}

void cp_form_update(cp_layer_t *l, const xiaotai_ui_layer_t *layer)
{
    cp_form_t *form = l->form;
    if (!form) return;
    const xiaotai_view_t *v = &layer->view;
    if (layer->changed & (XIAOTAI_CHANGED_FIELDS | XIAOTAI_CHANGED_FOCUS) || form->dirty) {
        form->dirty = false;
        uint8_t first = INACTIVE;
        for (uint8_t i = 0; i < form->count && i < v->field_count; ++i) {
            field_t *f = &form->field[i];
            const bool focused = layer->focus_kind == XIAOTAI_UI_FOCUS_FIELD && layer->focus == i;
            update_field(f, &v->fields[i], focused);
            if (focused && (layer->changed & XIAOTAI_CHANGED_FOCUS)) lv_obj_scroll_to_view(f->card, LV_ANIM_OFF);
            if (f->kind == XIAOTAI_FIELD_DIGITS && f->editable && first == INACTIVE) first = i;
        }
        if (form->selected == INACTIVE || form->selected >= form->count || !form->field[form->selected].editable ||
            form->field[form->selected].kind != XIAOTAI_FIELD_DIGITS)
            form->selected = first;
    }
    if (layer->changed & XIAOTAI_CHANGED_ACTIONS) {
        form->primary = INACTIVE;
        form->primary_allowed = false;
        bool footer = false;
        for (uint8_t i = 0; i < v->action_count && i < XIAOTAI_VIEW_ACTIONS_MAX; ++i) {
            const xiaotai_view_action_t *a = &v->actions[i];
            if (a->role == XIAOTAI_ROLE_PRIMARY && form->primary == INACTIVE) {
                form->primary = i;
                form->primary_allowed = unrestricted(a->state) && cp_some(a->intent);
                /* The keypad's confirm key stands in for it. */
                if (form->keypad) cp_show(l->action[i].obj, false);
            }
            if (l->action[i].obj && lv_obj_get_parent(l->action[i].obj) == l->footer)
                footer |= !lv_obj_has_flag(l->action[i].obj, LV_OBJ_FLAG_HIDDEN);
        }
        cp_show(l->footer, footer);
    }
    cp_rows_update(l, layer, false);
    if (l->empty) cp_show(l->empty, false);
    if (form->keypad) sync_keypad(form);
}

void cp_form_free(cp_layer_t *l)
{
    xiaotai_mem_free(l->form);
    l->form = NULL;
}

static void emit(const cp_layer_t *l, lv_obj_t *obj, uint8_t element, uint16_t index, const char *text,
                 xiaotai_ui_control_t *out, size_t capacity, size_t *count)
{
    xiaotai_ui_control_t *slot = out && *count < capacity ? out + *count : NULL;
    if (!cp_measure_obj(obj, l->index, element, index, slot)) return;
    if (slot && element == XIAOTAI_UI_ELEMENT_OTHER) {
        size_t n = strlen(text);
        if (n >= sizeof(slot->text)) n = sizeof(slot->text) - 1U;
        memcpy(slot->text, text, n);
        slot->text[n] = 0;
    }
    ++*count;
}

size_t cp_form_controls(cp_layer_t *l, xiaotai_ui_control_t *out, size_t capacity)
{
    cp_form_t *form = l->form;
    if (!form) return 0;
    size_t count = 0;
#define EMIT(o_, e_, i_, t_) emit(l, (o_), (e_), (i_), (t_), out, capacity, &count)
    for (uint8_t i = 0; i < form->count; ++i) {
        field_t *f = &form->field[i];
        if (f->kind == XIAOTAI_FIELD_STEPPER) {
            EMIT(f->minus, XIAOTAI_UI_ELEMENT_FIELD, i, "");
            EMIT(f->plus, XIAOTAI_UI_ELEMENT_FIELD, i, "");
        } else if (f->kind == XIAOTAI_FIELD_SLIDER) {
            EMIT(f->slider, XIAOTAI_UI_ELEMENT_FIELD, i, "");
        } else {
            EMIT(f->card, XIAOTAI_UI_ELEMENT_FIELD, i, "");
        }
        if (f->chips)
            for (uint32_t c = 0; c < lv_obj_get_child_count(f->chips); ++c) {
                lv_obj_t *chip = lv_obj_get_child(f->chips, (int32_t)c);
                EMIT(chip, XIAOTAI_UI_ELEMENT_OTHER, 0, lv_label_get_text(lv_obj_get_child(chip, 0)));
            }
    }
    for (uint8_t i = 0; i < KEYS; ++i) {
        if (!form->key[i].obj) continue;
        if (i == KEY_CONFIRM && form->primary != INACTIVE) EMIT(form->key[i].obj, XIAOTAI_UI_ELEMENT_ACTION, form->primary, "");
        else EMIT(form->key[i].obj, XIAOTAI_UI_ELEMENT_OTHER, 0, i == KEY_BACKSPACE ? "backspace" : key_text[i]);
    }
#undef EMIT
    return count;
}
