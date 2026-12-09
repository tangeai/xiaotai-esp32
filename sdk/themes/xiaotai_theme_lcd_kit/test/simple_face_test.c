// SPDX-License-Identifier: MIT
/* The simple face (xiaotai/theme_lcd_simple_face.h): every emotion name gives
 * a look of its own and the aliases their emotion's, the phase goes before
 * the emotion, blinking keeps to the clock, and every look in every state
 * draws something, inside the bounds the header gives, at the sizes the
 * themes use; speaking opens the mouth further with the level. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"
#include "xiaotai/theme_lcd_simple_face.h"
#include "xiaotai/view.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%d: %s\n", __LINE__, #c); abort(); } } while (0)

static const char *const emotions[] = {
    "neutral", "happy", "laughing", "funny", "sad", "angry", "crying", "loving", "embarrassed", "surprised",
    "shocked", "thinking", "winking", "cool", "relaxed", "delicious", "kissy", "confident", "sleepy", "silly",
    "confused", "listening", "ambient", XIAOTAI_EMOTION_OFFLINE, XIAOTAI_EMOTION_ERROR,
};
enum { EMOTIONS = sizeof(emotions) / sizeof(emotions[0]) };
static const char *const aliases[][2] = {
    {"calm", "neutral"}, {"excited", "laughing"}, {"curious", "confused"}, {"proud", "confident"},
    {"moved", "loving"}, {"speech", "listening"}, {"gentle", "relaxed"}, {"comfort", "loving"},
    {"serious", "confident"}, {XIAOTAI_EMOTION_RINGING, "surprised"}, {XIAOTAI_EMOTION_DIALING, "listening"},
};

enum { SIDE = 220 };
static lv_obj_t *canvas;
static lv_draw_buf_t *buffer;

typedef struct { size_t ink; int32_t left, top, right, bottom; uint32_t hash; } picture_t;

static picture_t paint(int32_t size, const xiaotai_theme_lcd_simple_face_t *face)
{
    lv_canvas_fill_bg(canvas, lv_color_black(), LV_OPA_COVER);
    lv_layer_t layer;
    lv_canvas_init_layer(canvas, &layer);
    xiaotai_theme_lcd_simple_draw(&layer, SIDE / 2, SIDE / 2, size, face);
    lv_canvas_finish_layer(canvas, &layer);
    picture_t p = {.left = SIDE, .top = SIDE, .right = -1, .bottom = -1, .hash = 2166136261u};
    for (int32_t y = 0; y < SIDE; ++y) {
        const uint16_t *row = (const uint16_t *)(buffer->data + (size_t)y * buffer->header.stride);
        for (int32_t x = 0; x < SIDE; ++x) {
            p.hash = (p.hash ^ row[x]) * 16777619u;
            if (!row[x]) continue;
            ++p.ink;
            if (x < p.left) p.left = x;
            if (x > p.right) p.right = x;
            if (y < p.top) p.top = y;
            if (y > p.bottom) p.bottom = y;
        }
    }
    return p;
}

static xiaotai_theme_lcd_simple_face_t face_of(uint8_t look)
{
    return (xiaotai_theme_lcd_simple_face_t){.look = look, .ink = 0xffffff, .blush = 0xff4060};
}

static void names(void)
{
    uint8_t looks[EMOTIONS];
    for (size_t i = 0; i < EMOTIONS; ++i) {
        looks[i] = xiaotai_theme_lcd_simple_look(emotions[i], XIAOTAI_TALK_IDLE);
        for (size_t j = 0; j < i; ++j) CHECK(looks[i] != looks[j]);
    }
    const uint8_t neutral = looks[0];
    CHECK(xiaotai_theme_lcd_simple_look(NULL, XIAOTAI_TALK_IDLE) == neutral);
    CHECK(xiaotai_theme_lcd_simple_look("", XIAOTAI_TALK_IDLE) == neutral);
    CHECK(xiaotai_theme_lcd_simple_look("开心", XIAOTAI_TALK_IDLE) == neutral);   /* themes get theme names */
    for (size_t i = 0; i < sizeof(aliases) / sizeof(aliases[0]); ++i)
        CHECK(xiaotai_theme_lcd_simple_look(aliases[i][0], XIAOTAI_TALK_IDLE) ==
              xiaotai_theme_lcd_simple_look(aliases[i][1], XIAOTAI_TALK_IDLE));
    /* Listening and thinking look the same whatever the emotion; speaking
     * keeps the emotion's eyes, so it blinks when they do. */
    const uint8_t listening = xiaotai_theme_lcd_simple_look("listening", XIAOTAI_TALK_IDLE);
    const uint8_t thinking = xiaotai_theme_lcd_simple_look("thinking", XIAOTAI_TALK_IDLE);
    for (size_t i = 0; i < EMOTIONS; ++i) {
        CHECK(xiaotai_theme_lcd_simple_look(emotions[i], XIAOTAI_TALK_LISTENING) == listening);
        CHECK(xiaotai_theme_lcd_simple_look(emotions[i], XIAOTAI_TALK_THINKING) == thinking);
        const uint8_t speaking = xiaotai_theme_lcd_simple_look(emotions[i], XIAOTAI_TALK_SPEAKING);
        CHECK(speaking != looks[i]);
        CHECK(xiaotai_theme_lcd_simple_blinks(speaking) == xiaotai_theme_lcd_simple_blinks(looks[i]));
    }
}

static void blinking(void)
{
    const uint8_t open = xiaotai_theme_lcd_simple_look("neutral", XIAOTAI_TALK_IDLE);
    const uint8_t glad = xiaotai_theme_lcd_simple_look("happy", XIAOTAI_TALK_IDLE);
    bool shut = true;
    CHECK(xiaotai_theme_lcd_simple_blink(glad, 0, &shut) == 0 && !shut);
    CHECK(!xiaotai_theme_lcd_simple_blinks(xiaotai_theme_lcd_simple_look(XIAOTAI_EMOTION_OFFLINE, 0)));
    /* Shut for a moment every few seconds, and the delay is when that changes. */
    size_t shut_ms = 0;
    uint32_t changes = 0;
    bool was = false;
    for (uint32_t now = 1; now <= 60000; ++now) {
        const uint32_t next = xiaotai_theme_lcd_simple_blink(open, now, &shut);
        CHECK(next > 0 && next <= 5000);
        bool later;
        (void)xiaotai_theme_lcd_simple_blink(open, now + next - 1, &later);
        CHECK(later == shut);
        (void)xiaotai_theme_lcd_simple_blink(open, now + next, &later);
        CHECK(later != shut);
        shut_ms += shut;
        changes += shut != was;
        was = shut;
    }
    CHECK(changes >= 20 && changes <= 32);          /* 10 to 16 blinks a minute */
    CHECK(shut_ms > 1000 && shut_ms < 3000);         /* about 0.1 to 0.2 s each */
}

static void drawing(void)
{
    static const int32_t sizes[] = {60, 124, 128, 180};
    for (size_t k = 0; k < sizeof(sizes) / sizeof(sizes[0]); ++k) {
        const int32_t size = sizes[k];
        uint32_t hashes[EMOTIONS];
        for (size_t i = 0; i < EMOTIONS; ++i) {
            const uint8_t idle = xiaotai_theme_lcd_simple_look(emotions[i], XIAOTAI_TALK_IDLE);
            const uint8_t speaking = xiaotai_theme_lcd_simple_look(emotions[i], XIAOTAI_TALK_SPEAKING);
            size_t opened = 0;
            for (int state = 0; state < 6; ++state) {
                xiaotai_theme_lcd_simple_face_t face = face_of(state < 2 ? idle : speaking);
                face.shut = state == 1;
                face.open = (uint8_t)(state < 2 ? 0 : state - 2);
                const picture_t p = paint(size, &face);
                if (!p.ink || p.left < SIDE / 2 - size * 36 / 100 - 2 || p.right > SIDE / 2 + size * 36 / 100 + 2 ||
                    p.top < SIDE / 2 - size * 31 / 100 - 2 || p.bottom > SIDE / 2 + size * 27 / 100 + 2) {
                    fprintf(stderr, "%s state %d size %d: %zu px in %d,%d..%d,%d\n", emotions[i], state, (int)size,
                            p.ink, (int)p.left, (int)p.top, (int)p.right, (int)p.bottom);
                    CHECK(false);
                }
                /* Enough to see: a percent of the round's square at least. */
                CHECK(p.ink * 100 >= (size_t)(size * size));
                if (state == 0) hashes[i] = p.hash;
                if (state == 1 && !xiaotai_theme_lcd_simple_blinks(idle)) CHECK(p.hash == hashes[i]);
                if (state == 1 && xiaotai_theme_lcd_simple_blinks(idle)) CHECK(p.hash != hashes[i]);
                if (state >= 2) {
                    if (state > 2) CHECK(p.ink > opened);   /* wider with the voice */
                    opened = p.ink;
                }
            }
            for (size_t j = 0; j < i; ++j) CHECK(hashes[i] != hashes[j]);
        }
    }
    /* Out of range and no face: nothing, and no crash. */
    xiaotai_theme_lcd_simple_face_t face = face_of(0xff);
    CHECK(paint(124, &face).ink > 0);   /* an unknown look draws as neutral */
    CHECK(paint(4, &face).ink == 0);
    lv_layer_t layer;
    lv_canvas_init_layer(canvas, &layer);
    xiaotai_theme_lcd_simple_draw(&layer, 0, 0, 124, NULL);
    xiaotai_theme_lcd_simple_draw(NULL, 0, 0, 124, &face);
    lv_canvas_finish_layer(canvas, &layer);
}

int main(void)
{
    names();
    blinking();
    lv_init();
    lv_display_t *display = lv_display_create(SIDE, SIDE);
    buffer = lv_draw_buf_create(SIDE, SIDE, LV_COLOR_FORMAT_RGB565, LV_STRIDE_AUTO);
    CHECK(display && buffer);
    canvas = lv_canvas_create(lv_screen_active());
    lv_canvas_set_draw_buf(canvas, buffer);
    drawing();
    lv_obj_delete(canvas);
    lv_draw_buf_destroy(buffer);
    lv_display_delete(display);
    lv_deinit();
    printf("simple face: %d names, blinking, drawing at 4 sizes\n", (int)EMOTIONS);
    return 0;
}
