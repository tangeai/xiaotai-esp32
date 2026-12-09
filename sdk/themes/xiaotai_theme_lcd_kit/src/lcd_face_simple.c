// SPDX-License-Identifier: MIT
/* The simple face (xiaotai/theme_lcd_simple_face.h): a look is four small
 * numbers (eyes, mouth, brows, cheeks), each part a few LVGL shapes. All of
 * it is constant data and code; drawing adds LVGL draw tasks only for the
 * shapes inside the area being drawn. */
#include <string.h>
#include "lvgl.h"
#include "src/misc/lv_area_private.h"   /* lv_area_intersect() */
#include "xiaotai/theme_lcd_simple_face.h"
#include "xiaotai/view.h"

enum {
    EYES_OPEN, EYES_WIDE, EYES_HALF, EYES_GLAD, EYES_CLOSED, EYES_LINE, EYES_UP, EYES_WINK, EYES_ODD, EYES_SHADES,
    EYES_CROSS,
};
enum {
    MOUTH_SMILE, MOUTH_GRIN, MOUTH_FLAT, MOUTH_SMALL, MOUTH_FROWN, MOUTH_O, MOUTH_GASP, MOUTH_KISS, MOUTH_WAVE,
    MOUTH_SMIRK, MOUTH_TONGUE,
};
enum { BROWS_NONE, BROWS_CROSS, BROWS_WORRIED, BROWS_RAISED };
enum { EXTRA_NONE, EXTRA_BLUSH, EXTRA_TEARS };

/* The looks; the first 23 in the order of the emotion names of xiaotai/theme_lcd.h. */
enum {
    LOOK_NEUTRAL, LOOK_HAPPY, LOOK_LAUGHING, LOOK_FUNNY, LOOK_SAD, LOOK_ANGRY, LOOK_CRYING, LOOK_LOVING,
    LOOK_EMBARRASSED, LOOK_SURPRISED, LOOK_SHOCKED, LOOK_THINKING, LOOK_WINKING, LOOK_COOL, LOOK_RELAXED,
    LOOK_DELICIOUS, LOOK_KISSY, LOOK_CONFIDENT, LOOK_SLEEPY, LOOK_SILLY, LOOK_CONFUSED, LOOK_LISTENING,
    LOOK_AMBIENT, LOOK_OFFLINE, LOOK_ERROR, LOOK_COUNT,
    /* Speaking: the eyes of the look, the mouth open by the level. */
    LOOK_SPEAKING = 0x80,
};

typedef struct { uint8_t eyes, mouth, brows, extra; } look_t;

static const look_t looks[LOOK_COUNT] = {
    [LOOK_NEUTRAL] = {EYES_OPEN, MOUTH_SMILE, BROWS_NONE, EXTRA_NONE},
    [LOOK_HAPPY] = {EYES_GLAD, MOUTH_SMILE, BROWS_NONE, EXTRA_NONE},
    [LOOK_LAUGHING] = {EYES_GLAD, MOUTH_GRIN, BROWS_NONE, EXTRA_NONE},
    [LOOK_FUNNY] = {EYES_WINK, MOUTH_TONGUE, BROWS_NONE, EXTRA_NONE},
    [LOOK_SAD] = {EYES_OPEN, MOUTH_FROWN, BROWS_WORRIED, EXTRA_NONE},
    [LOOK_ANGRY] = {EYES_HALF, MOUTH_FROWN, BROWS_CROSS, EXTRA_NONE},
    [LOOK_CRYING] = {EYES_CLOSED, MOUTH_FROWN, BROWS_WORRIED, EXTRA_TEARS},
    [LOOK_LOVING] = {EYES_GLAD, MOUTH_SMILE, BROWS_NONE, EXTRA_BLUSH},
    [LOOK_EMBARRASSED] = {EYES_OPEN, MOUTH_SMALL, BROWS_NONE, EXTRA_BLUSH},
    [LOOK_SURPRISED] = {EYES_WIDE, MOUTH_O, BROWS_RAISED, EXTRA_NONE},
    [LOOK_SHOCKED] = {EYES_WIDE, MOUTH_GASP, BROWS_RAISED, EXTRA_NONE},
    [LOOK_THINKING] = {EYES_UP, MOUTH_SMALL, BROWS_NONE, EXTRA_NONE},
    [LOOK_WINKING] = {EYES_WINK, MOUTH_SMILE, BROWS_NONE, EXTRA_NONE},
    [LOOK_COOL] = {EYES_SHADES, MOUTH_SMIRK, BROWS_NONE, EXTRA_NONE},
    [LOOK_RELAXED] = {EYES_CLOSED, MOUTH_SMILE, BROWS_NONE, EXTRA_NONE},
    [LOOK_DELICIOUS] = {EYES_GLAD, MOUTH_TONGUE, BROWS_NONE, EXTRA_NONE},
    [LOOK_KISSY] = {EYES_CLOSED, MOUTH_KISS, BROWS_NONE, EXTRA_BLUSH},
    [LOOK_CONFIDENT] = {EYES_HALF, MOUTH_SMIRK, BROWS_NONE, EXTRA_NONE},
    [LOOK_SLEEPY] = {EYES_LINE, MOUTH_SMALL, BROWS_NONE, EXTRA_NONE},
    [LOOK_SILLY] = {EYES_ODD, MOUTH_TONGUE, BROWS_NONE, EXTRA_NONE},
    [LOOK_CONFUSED] = {EYES_ODD, MOUTH_WAVE, BROWS_NONE, EXTRA_NONE},
    [LOOK_LISTENING] = {EYES_WIDE, MOUTH_SMILE, BROWS_RAISED, EXTRA_NONE},
    [LOOK_AMBIENT] = {EYES_OPEN, MOUTH_SMALL, BROWS_NONE, EXTRA_NONE},
    [LOOK_OFFLINE] = {EYES_LINE, MOUTH_FLAT, BROWS_NONE, EXTRA_NONE},
    [LOOK_ERROR] = {EYES_CROSS, MOUTH_FROWN, BROWS_NONE, EXTRA_NONE},
};

static const struct { const char *name; uint8_t look; } names[] = {
    {"neutral", LOOK_NEUTRAL}, {"happy", LOOK_HAPPY}, {"laughing", LOOK_LAUGHING}, {"funny", LOOK_FUNNY},
    {"sad", LOOK_SAD}, {"angry", LOOK_ANGRY}, {"crying", LOOK_CRYING}, {"loving", LOOK_LOVING},
    {"embarrassed", LOOK_EMBARRASSED}, {"surprised", LOOK_SURPRISED}, {"shocked", LOOK_SHOCKED},
    {"thinking", LOOK_THINKING}, {"winking", LOOK_WINKING}, {"cool", LOOK_COOL}, {"relaxed", LOOK_RELAXED},
    {"delicious", LOOK_DELICIOUS}, {"kissy", LOOK_KISSY}, {"confident", LOOK_CONFIDENT}, {"sleepy", LOOK_SLEEPY},
    {"silly", LOOK_SILLY}, {"confused", LOOK_CONFUSED}, {"listening", LOOK_LISTENING}, {"ambient", LOOK_AMBIENT},
    /* The aliases of xiaotai/theme_lcd.h. */
    {"calm", LOOK_NEUTRAL}, {"excited", LOOK_LAUGHING}, {"curious", LOOK_CONFUSED}, {"proud", LOOK_CONFIDENT},
    {"moved", LOOK_LOVING}, {"speech", LOOK_LISTENING}, {"gentle", LOOK_RELAXED}, {"comfort", LOOK_LOVING},
    {"serious", LOOK_CONFIDENT},
    /* The states of xiaotai/view.h. */
    {XIAOTAI_EMOTION_RINGING, LOOK_SURPRISED}, {XIAOTAI_EMOTION_DIALING, LOOK_LISTENING},
    {XIAOTAI_EMOTION_OFFLINE, LOOK_OFFLINE}, {XIAOTAI_EMOTION_ERROR, LOOK_ERROR},
};

uint8_t xiaotai_theme_lcd_simple_look(const char *emotion, uint8_t phase)
{
    if (phase == XIAOTAI_TALK_LISTENING) return LOOK_LISTENING;
    if (phase == XIAOTAI_TALK_THINKING) return LOOK_THINKING;
    uint8_t look = LOOK_NEUTRAL;
    for (size_t i = 0; emotion && i < sizeof(names) / sizeof(names[0]); ++i)
        if (!strcmp(emotion, names[i].name)) {
            look = names[i].look;
            break;
        }
    return phase == XIAOTAI_TALK_SPEAKING ? (uint8_t)(look | LOOK_SPEAKING) : look;
}

static const look_t *look_of(uint8_t look)
{
    const uint8_t index = (uint8_t)(look & ~LOOK_SPEAKING);
    return &looks[index < LOOK_COUNT ? index : LOOK_NEUTRAL];
}

bool xiaotai_theme_lcd_simple_blinks(uint8_t look)
{
    const uint8_t eyes = look_of(look)->eyes;
    return eyes == EYES_OPEN || eyes == EYES_WIDE || eyes == EYES_UP || eyes == EYES_ODD;
}

/* A blink of 140 ms every 4.2 s. */
enum { BLINK_EVERY_MS = 4200, BLINK_MS = 140 };

uint32_t xiaotai_theme_lcd_simple_blink(uint8_t look, uint32_t now_ms, bool *shut)
{
    *shut = false;
    if (!xiaotai_theme_lcd_simple_blinks(look)) return 0;
    const uint32_t into = now_ms % BLINK_EVERY_MS;
    *shut = into < BLINK_MS;
    return *shut ? BLINK_MS - into : BLINK_EVERY_MS - into;
}

/* ---------------------------------------------------------------- drawing */

typedef struct {
    lv_layer_t *layer;
    int32_t x, y, size;
    lv_color_t ink;
} pen_t;

/* Hundredths of the size, in pixels from the middle. */
static int32_t at(const pen_t *p, int32_t v)
{
    return (v * p->size + (v < 0 ? -50 : 50)) / 100;
}

/* Only shapes in the part of the screen being drawn become draw tasks. */
static bool inside(const pen_t *p, const lv_area_t *area)
{
    lv_area_t common;
    return lv_area_intersect(&common, area, &p->layer->_clip_area);
}

/* A filled rounded shape w x h around (cx, cy): a pill, or a dot where w == h. */
static void blob(const pen_t *p, int32_t cx, int32_t cy, int32_t w, int32_t h, int32_t radius, lv_color_t color,
                 lv_opa_t opa)
{
    const int32_t pw = at(p, w) > 1 ? at(p, w) : 2, ph = at(p, h) > 1 ? at(p, h) : 2;
    const lv_area_t area = {p->x + at(p, cx) - pw / 2, p->y + at(p, cy) - ph / 2,
                            p->x + at(p, cx) - pw / 2 + pw - 1, p->y + at(p, cy) - ph / 2 + ph - 1};
    if (!inside(p, &area)) return;
    lv_draw_fill_dsc_t dsc;
    lv_draw_fill_dsc_init(&dsc);
    dsc.color = color;
    dsc.opa = opa;
    dsc.radius = radius < 0 ? LV_RADIUS_CIRCLE : at(p, radius);
    lv_draw_fill(p->layer, &dsc, &area);
}

static void line(const pen_t *p, int32_t x1, int32_t y1, int32_t x2, int32_t y2, int32_t width)
{
    lv_draw_line_dsc_t dsc;
    lv_draw_line_dsc_init(&dsc);
    dsc.p1.x = p->x + at(p, x1);
    dsc.p1.y = p->y + at(p, y1);
    dsc.p2.x = p->x + at(p, x2);
    dsc.p2.y = p->y + at(p, y2);
    dsc.width = at(p, width) > 1 ? at(p, width) : 2;
    const lv_area_t area = {LV_MIN(dsc.p1.x, dsc.p2.x) - dsc.width, LV_MIN(dsc.p1.y, dsc.p2.y) - dsc.width,
                            LV_MAX(dsc.p1.x, dsc.p2.x) + dsc.width, LV_MAX(dsc.p1.y, dsc.p2.y) + dsc.width};
    if (!inside(p, &area)) return;
    dsc.color = p->ink;
    dsc.round_start = dsc.round_end = 1;
    lv_draw_line(p->layer, &dsc);
}

/* An arc of the circle of `radius` (outer edge) around (cx, cy), angles in
 * degrees clockwise from three o'clock; width >= radius fills the sector. */
static void arc(const pen_t *p, int32_t cx, int32_t cy, int32_t radius, int32_t width, int32_t from, int32_t to)
{
    lv_draw_arc_dsc_t dsc;
    lv_draw_arc_dsc_init(&dsc);
    dsc.center.x = p->x + at(p, cx);
    dsc.center.y = p->y + at(p, cy);
    dsc.radius = (uint16_t)at(p, radius);
    const lv_area_t area = {dsc.center.x - dsc.radius, dsc.center.y - dsc.radius, dsc.center.x + dsc.radius,
                            dsc.center.y + dsc.radius};
    if (!inside(p, &area)) return;
    dsc.width = at(p, width) > 1 ? at(p, width) : 2;
    dsc.start_angle = from;
    dsc.end_angle = to;
    dsc.color = p->ink;
    dsc.rounded = width < radius;
    lv_draw_arc(p->layer, &dsc);
}

/* One eye of kind EYES_*, its middle cx across; how high is the kind's. */
static void eye(const pen_t *p, int kind, int32_t cx)
{
    switch (kind) {
    case EYES_WIDE: blob(p, cx, -8, 16, 23, -1, p->ink, LV_OPA_COVER); break;
    case EYES_HALF: blob(p, cx, -4, 13, 8, -1, p->ink, LV_OPA_COVER); break;
    case EYES_GLAD: arc(p, cx, -1, 9, 4, 200, 340); break;
    case EYES_CLOSED: arc(p, cx, -11, 9, 4, 20, 160); break;
    case EYES_LINE: line(p, cx - 7, -6, cx + 7, -6, 4); break;
    case EYES_UP: blob(p, cx + 4, -14, 11, 16, -1, p->ink, LV_OPA_COVER); break;
    case EYES_SHADES: blob(p, cx, -8, 22, 13, 4, p->ink, LV_OPA_COVER); break;
    case EYES_CROSS:
        line(p, cx - 6, -14, cx + 6, -2, 4);
        line(p, cx - 6, -2, cx + 6, -14, 4);
        break;
    default: blob(p, cx, -8, 11, 18, -1, p->ink, LV_OPA_COVER); break;
    }
}

static void mouth(const pen_t *p, const look_t *look, uint8_t open, lv_color_t blush, bool speaking)
{
    if (speaking) {
        /* Closed to a slit between words, open with the voice. */
        blob(p, 0, 17, 16, 4 + 4 * (open > 3 ? 3 : open), -1, p->ink, LV_OPA_COVER);
        return;
    }
    switch (look->mouth) {
    case MOUTH_GRIN: arc(p, 0, 7, 14, 14, 0, 180); break;
    case MOUTH_FLAT: line(p, -9, 18, 9, 18, 4); break;
    case MOUTH_SMALL: line(p, -5, 18, 5, 18, 4); break;
    case MOUTH_FROWN: arc(p, 0, 29, 12, 4, 215, 325); break;
    case MOUTH_O: arc(p, 0, 18, 6, 3, 0, 360); break;
    case MOUTH_GASP: blob(p, 0, 19, 12, 16, -1, p->ink, LV_OPA_COVER); break;
    case MOUTH_KISS: blob(p, 0, 18, 7, 7, -1, p->ink, LV_OPA_COVER); break;
    case MOUTH_WAVE:
        line(p, -10, 19, -3, 15, 3);
        line(p, -3, 15, 3, 19, 3);
        line(p, 3, 19, 10, 15, 3);
        break;
    case MOUTH_SMIRK: arc(p, 3, 7, 11, 4, 15, 105); break;
    case MOUTH_TONGUE:
        blob(p, 5, 22, 8, 9, -1, blush, LV_OPA_COVER);
        arc(p, 0, 6, 13, 4, 30, 150);
        break;
    default: arc(p, 0, 6, 13, 4, 30, 150); break;
    }
}

void xiaotai_theme_lcd_simple_draw(void *layer, int32_t x, int32_t y, int32_t size,
                                   const xiaotai_theme_lcd_simple_face_t *face)
{
    if (!layer || !face || size < 8) return;
    const pen_t p = {.layer = layer, .x = x, .y = y, .size = size, .ink = lv_color_hex(face->ink)};
    const look_t *look = look_of(face->look);
    const lv_color_t blush = lv_color_hex(face->blush);
    if (look->extra == EXTRA_BLUSH) {
        blob(&p, -30, 8, 12, 6, -1, blush, LV_OPA_70);
        blob(&p, 30, 8, 12, 6, -1, blush, LV_OPA_70);
    }
    /* Left and right as seen: a wink closes the right eye, odd eyes are wide on the left. */
    if (face->shut && xiaotai_theme_lcd_simple_blinks(face->look)) {
        eye(&p, EYES_LINE, -20);
        eye(&p, EYES_LINE, 20);
    } else if (look->eyes == EYES_WINK) {
        eye(&p, EYES_OPEN, -20);
        eye(&p, EYES_GLAD, 20);
    } else if (look->eyes == EYES_ODD) {
        eye(&p, EYES_WIDE, -20);
        eye(&p, EYES_HALF, 20);
    } else if (look->eyes == EYES_UP) {
        eye(&p, EYES_UP, -20);
        eye(&p, EYES_UP, 20);
    } else {
        eye(&p, look->eyes, -20);
        eye(&p, look->eyes, 20);
        if (look->eyes == EYES_SHADES) line(&p, -9, -10, 9, -10, 3);
    }
    if (look->extra == EXTRA_TEARS) {
        const lv_color_t white = lv_color_white();
        blob(&p, -20, 5, 5, 10, -1, white, LV_OPA_80);
        blob(&p, 20, 5, 5, 10, -1, white, LV_OPA_80);
    }
    switch (look->brows) {
    case BROWS_CROSS:
        line(&p, -29, -24, -12, -18, 4);
        line(&p, 29, -24, 12, -18, 4);
        break;
    case BROWS_WORRIED:
        line(&p, -28, -18, -13, -25, 4);
        line(&p, 28, -18, 13, -25, 4);
        break;
    case BROWS_RAISED:
        line(&p, -27, -27, -14, -29, 4);
        line(&p, 27, -27, 14, -29, 4);
        break;
    default: break;
    }
    mouth(&p, look, face->open, blush, (face->look & LOOK_SPEAKING) != 0);
}
