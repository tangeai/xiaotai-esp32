// SPDX-License-Identifier: MIT
#pragma once
/* Internals of the compact theme: the palette, the shared styles, the layer
 * a view is built into and the helpers the page builders share. */
#include <stdbool.h>
#include <stdint.h>
#include "xiaotai/theme_lcd_caption.h"
#include "lvgl.h"
#include "xiaotai/theme_compact.h"
#include "xiaotai/theme_lcd_simple_face.h"
#include "xiaotai/theme_lcd.h"

/* Black where nothing is drawn, raised surfaces in cool greys, the brand sky
 * blue as the one accent; green, red and violet only where they mean
 * something (answer, end, the assistant thinking). The greys are exact RGB565
 * values, so they do not turn green on the panel. */
enum {
    CP_BLACK = 0x000000, CP_CARD = 0x181c20, CP_CARD_HIGH = 0x202830, CP_PRESSED = 0x303840,
    CP_LINE = 0x303840, CP_TEXT = 0xffffff, CP_MUTED = 0x9098a0, CP_FAINT = 0x586068,
    CP_ACCENT = 0x58c8f0, CP_ACCENT_DEEP = 0x2070c8, CP_ACCENT_DIM = 0x183848, CP_ACCENT_INK = 0x002030,
    CP_POSITIVE = 0x30d058, CP_POSITIVE_DIM = 0x184828, CP_DESTRUCTIVE = 0xf04838, CP_DESTRUCTIVE_DIM = 0x482020,
    CP_THINKING = 0xa080f8, CP_SPEAKING = 0x48d8b0, CP_WARNING = 0xf8b850, CP_USER_WORDS = 0xb0d8f0,
};

/* What a layer was built as besides the view kinds. */
enum { CP_BUILT_TEMPLATE = 0x40, CP_BUILT_FALLBACK = 0x41 };

typedef struct cp_state cp_state_t;
typedef struct cp_layer cp_layer_t;

/* One operable widget and the element of the view it stands for. Rows of a
 * list draw their words themselves (cp_row_draw): no label objects. */
typedef struct {
    cp_layer_t *layer;
    lv_obj_t *obj, *label, *icon, *badge;   /* badge: the circle of a round button */
    char *text;                  /* row: the label as it fits, then the detail (one block) */
    const char *detail;          /* row: inside text, or NULL */
    const char *glyph;           /* row: icon at the start */
    const char *mark;            /* row: icon at the end (chevron, check) */
    uint32_t text_color, glyph_color, mark_color;
    uint16_t index;
    uint8_t element;
    int8_t tone;                 /* CP_TONE_* applied, -1: none yet */
    bool hold, down;             /* HOLD action held from the pointer, and that press under way */
    bool tile;                   /* row drawn as a grid tile */
    bool small_label;            /* row: the label in the small face (information too long for the large) */
} cp_ctl_t;

struct cp_form;

struct cp_layer {
    cp_state_t *s;
    uint8_t index;               /* xiaotai_view_layer_t */
    uint8_t built;               /* view kind, or CP_BUILT_* */
    uint32_t shape;              /* what the build depends on (cp_shape) */
    char id[24];                 /* the view's id when built ("" for none or too long) */
    lv_obj_t *root;              /* the whole display; the overlay's dims the page */
    lv_obj_t *box;               /* the content: the page, or the dialog card */
    lv_obj_t *header, *body, *footer;
    lv_obj_t *title, *status, *text, *note, *timer, *clock, *date, *orb, *ring[3];
    lv_obj_t *picture, *plate, *arc, *empty, *avatar, *avatar_text;
    lv_obj_t *figure;            /* the actor's widget, under everything on the page */
    lv_obj_t *figure_tap;        /* where a tap on her is the orb's action */
    cp_ctl_t action[XIAOTAI_VIEW_ACTIONS_MAX];
    cp_ctl_t indicator[XIAOTAI_VIEW_INDICATORS_MAX];
    cp_ctl_t *item;              /* item_count of them */
    uint16_t item_count;
    struct cp_form *form;
    xiaotai_theme_lcd_caption_t caption;   /* home and conversation: the page of `text` shown */
    const xiaotai_ui_template_t *custom;
    void *custom_state;
    xiaotai_ui_canvas_t canvas;
    /* A code picture painted from its modules. */
    const xiaotai_ui_image_t *code_image;
    uint8_t *qr;                 /* QR payload modules (qrcodegen layout) */
    lv_image_dsc_t code_source;
    int32_t code_side;
    int32_t spin;                /* indeterminate progress: the arc's angle */
    xiaotai_theme_lcd_simple_face_t face;   /* drawn on the orb */
};

struct cp_state {
    const xiaotai_ui_host_t *host;
    lv_obj_t *root;
    cp_layer_t *layer[3];
    int32_t width, height;
    int32_t unit;                /* 256ths: the display's size against the 368 x 448 design */
    const lv_font_t *text, *small, *icons, *icons_small, *digits, *digits_large, *digits_huge, *digits_giant;
    struct {
        lv_style_t box, header, body, footer, card, row, row_tall, tile, row_on, pressed, disabled;
        lv_style_t button, tone[5], tone_down[5], badge, round, title, muted, scrollbar, focus, sheet, toast;
        lv_style_t track, indicator, knob, chip, chip_on, key, icon, icon_small;
    } st;
    uint32_t spun_ms;
    bool asleep, template_toast;
    /* A character registered for this display (xiaotai/theme_lcd.h actors):
     * she stands on the idle and conversation pages in place of the orb. */
    const xiaotai_theme_lcd_actor_t *actor;
    void *actor_state;
};

/* Design pixels (368 x 448 screen) to display pixels. */
static inline int32_t cp_px(const cp_state_t *s, int32_t v) { return (v * s->unit + 128) / 256; }

/* Widgets (compact_kit.c). */
void cp_styles_init(cp_state_t *s);
void cp_styles_reset(cp_state_t *s);
lv_obj_t *cp_obj(lv_obj_t *parent, const lv_style_t *style);
lv_obj_t *cp_label(lv_obj_t *parent, const lv_style_t *style);
lv_obj_t *cp_image(lv_obj_t *parent);
lv_obj_t *cp_arc(lv_obj_t *parent);
lv_obj_t *cp_slider(lv_obj_t *parent);
void cp_text(lv_obj_t *label, const char *text);
void cp_show(lv_obj_t *obj, bool visible);
void cp_enable(lv_obj_t *obj, bool enabled);
bool cp_some(const char *text);
const char *cp_icon(const char *name);
const char *cp_wifi_icon(int32_t level);
/* Bind a widget to an element: its presses become inputs of that element. */
void cp_bind(cp_ctl_t *ctl, cp_layer_t *layer, lv_obj_t *obj, uint8_t element, uint16_t index);
/* A button: label, icon or both. tone: CP_TONE_*. */
enum { CP_TONE_NEUTRAL = 0, CP_TONE_ACCENT, CP_TONE_POSITIVE, CP_TONE_DESTRUCTIVE, CP_TONE_QUIET };
int cp_action_tone(const xiaotai_view_action_t *action);
lv_obj_t *cp_button(cp_ctl_t *ctl, cp_layer_t *layer, lv_obj_t *parent, uint16_t index, bool round);
void cp_button_set(cp_ctl_t *ctl, const char *label, const char *glyph, int tone, bool enabled);
/* A round button with its words under it (calls, conversation). */
lv_obj_t *cp_round(cp_ctl_t *ctl, cp_layer_t *layer, lv_obj_t *parent, uint16_t index, int32_t diameter);
void cp_round_set(cp_ctl_t *ctl, const char *label, const char *glyph, int tone, bool enabled);
/* A list row that draws its words. */
lv_obj_t *cp_row(cp_ctl_t *ctl, cp_layer_t *layer, lv_obj_t *parent, uint16_t index, bool tile);
void cp_row_set(cp_ctl_t *ctl, const xiaotai_view_item_t *item, bool focused, bool tile);
void cp_ctl_free(cp_ctl_t *ctl);
bool cp_measure(const cp_ctl_t *ctl, uint8_t layer, xiaotai_ui_control_t *out);
/* Where a visible object is on screen, as much of it as its parent shows. */
bool cp_measure_obj(lv_obj_t *obj, uint8_t layer, uint8_t element, uint16_t index, xiaotai_ui_control_t *out);
/* A plain object that draws `glyph` (a constant) in `font` in its middle, in its text colour. */
void cp_draw_glyph(lv_obj_t *obj, const char *glyph, const lv_font_t *font);
/* "12:05" from seconds. */
void cp_duration(char *out, size_t size, int32_t seconds);
/* A code to scan: a one-bit picture or a QR payload, painted from its modules. */
bool cp_code_show(cp_layer_t *l, const char *image, const char *payload, int32_t side);
void cp_code_drop(cp_layer_t *l);

/* Page builders (compact_pages.c). */
uint32_t cp_shape(const xiaotai_view_t *view, uint8_t layer);
void cp_build(cp_layer_t *l, const xiaotai_ui_layer_t *layer);
void cp_update(cp_layer_t *l, const xiaotai_ui_layer_t *layer, const xiaotai_ui_scene_t *scene);
uint32_t cp_pages_tick(cp_layer_t *l, uint32_t now_ms);
/* The header, body and footer of an ordinary page or dialog. */
void cp_frame(cp_layer_t *l, const xiaotai_view_t *view);
void cp_frame_update(cp_layer_t *l, const xiaotai_ui_layer_t *layer);
void cp_rows_build(cp_layer_t *l, const xiaotai_view_t *v, bool grid);
void cp_rows_update(cp_layer_t *l, const xiaotai_ui_layer_t *layer, bool grid);

/* Forms (compact_form.c). */
void cp_form_build(cp_layer_t *l, const xiaotai_view_t *view);
void cp_form_update(cp_layer_t *l, const xiaotai_ui_layer_t *layer);
void cp_form_free(cp_layer_t *l);
size_t cp_form_controls(cp_layer_t *l, xiaotai_ui_control_t *out, size_t capacity);
/* The form asked for another render (a choice opened or closed). */
bool cp_form_dirty(const cp_layer_t *l);
