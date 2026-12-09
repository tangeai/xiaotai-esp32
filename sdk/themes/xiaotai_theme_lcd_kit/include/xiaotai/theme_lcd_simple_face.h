// SPDX-License-Identifier: MIT
#pragma once
/* The simple face of the colour themes: two eyes and a mouth, drawn with
 * LVGL's own shapes (rounded rectangles, arcs, lines) while the object they
 * sit on is drawn. No picture, no table of strokes, no canvas: what a theme
 * keeps for it is one xiaotai_theme_lcd_simple_face_t, and the drawing
 * borrows LVGL's draw buffer for as long as it takes. It is the face of the
 * idle and conversation pages where the animated one is not built in
 * (XIAOTAI_THEME_LCD_FACE off: the build does that on a board without
 * external RAM) and of the compact theme (xiaotai/theme_compact.h).
 *
 * Every emotion name of xiaotai/theme_lcd.h (aliases included) and of
 * xiaotai/view.h is one of some two dozen looks; an unknown name looks
 * neutral. The conversation phase goes before the emotion: listening is
 * wide-eyed, thinking looks up, speaking keeps the emotion's eyes and opens
 * the mouth as far as the voice level says.
 *
 * The layer crosses this interface as void * (lv_layer_t *), so the header
 * needs no drawing library. xiaotai_theme_lcd_simple_draw() is [ui] (inside
 * an LVGL draw event); the others are [any]. */
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t look;   /* xiaotai_theme_lcd_simple_look() */
    uint8_t open;   /* speaking: how far the mouth is open, the view's level 0..3 */
    bool shut;      /* the eyes closed for a blink (xiaotai_theme_lcd_simple_blink()) */
    uint32_t ink;   /* RGB of the eyes, brows and mouth */
    uint32_t blush; /* RGB of the cheeks and the tongue */
} xiaotai_theme_lcd_simple_face_t;

/* The look for an emotion name (NULL: neutral) in a conversation phase
 * (xiaotai_talk_phase_t). */
uint8_t xiaotai_theme_lcd_simple_look(const char *emotion, uint8_t phase);

/* Whether a look has eyes open enough to blink. */
bool xiaotai_theme_lcd_simple_blinks(uint8_t look);

/* Blinking by the clock: whether the eyes of `look` are shut at now_ms, and
 * the milliseconds until that changes; 0 for a look that does not blink
 * (*shut is then false). */
uint32_t xiaotai_theme_lcd_simple_blink(uint8_t look, uint32_t now_ms, bool *shut);

/* Draw `face` into `layer` (lv_layer_t *) around (x, y), in display pixels.
 * `size` is the diameter of the round it is designed for: everything it
 * draws keeps within about 0.36 of it either side of x and from 0.31 above
 * y to 0.27 below. */
void xiaotai_theme_lcd_simple_draw(void *layer, int32_t x, int32_t y, int32_t size,
                                   const xiaotai_theme_lcd_simple_face_t *face);

#ifdef __cplusplus
}
#endif
