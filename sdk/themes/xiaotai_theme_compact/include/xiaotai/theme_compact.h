// SPDX-License-Identifier: MIT
#pragma once
/* Compact colour theme for small upright displays (RGB565, 300 to 480 pixels
 * either way, at least as tall as wide): the dense, round-cornered AMOLED
 * panels of wrist-sized and palm-sized boards, square ones included. It is
 * drawn for the screen at hand, not scaled from a landscape design: 26 px
 * text, controls a fingertip wide, one column, the buttons at the bottom
 * within reach of the thumb, black where nothing is (an AMOLED pixel that is
 * black is off).
 *
 * The idle page shows the time and a round button to talk, the conversation
 * the same button larger with rings that follow the voice. The button wears
 * the colour theme kit's simple face (xiaotai/theme_lcd_simple_face.h): two
 * eyes and a mouth that follow the emotion and the phase, blink, and open with
 * the voice. A character registered with the colour theme kit for the display
 * (xiaotai/theme_lcd.h actors, such as theme_character) stands on both pages
 * in place of the button: a tap on her is the button, the time moves into the
 * status row, words sit on a dark ground over her. Every generic view kind is
 * drawn, custom templates get the layer's area.
 *
 * Memory: it is made for chips without external RAM. Widgets share a few
 * styles set up once instead of carrying their own; list rows draw their
 * words instead of holding a label each; a code picture (a mini-program
 * code, a QR payload) is painted straight into the frame from its modules,
 * so it needs no picture buffer; the face is drawn with LVGL's shapes while
 * the button is drawn, with no objects or buffers of its own. The fonts, icons
 * and the simple face are the colour theme kit's (component
 * xiaotai_theme_lcd_kit, with its 26 px face).
 *
 * Match: 90 for an RGB565 display 300..480 wide and 300..480 high that is not
 * wider than tall; 0 for anything else and for XIAOTAI_DISPLAY_SLOW_REFRESH
 * (lists scroll and timers redraw every second). The manifest's display rule
 * is the same at build time. */
#include "xiaotai/port/err.h"
#include "xiaotai/ui_theme.h"

#ifdef __cplusplus
extern "C" {
#endif

#define XIAOTAI_THEME_COMPACT_NAME "compact"

/* UI task stack the theme asks for: building a page and drawing it. */
#define XIAOTAI_THEME_COMPACT_STACK_BYTES 10240U

extern const xiaotai_theme_t xiaotai_theme_compact;

/* Lifecycle unit "theme_compact" (theme.json): registers the theme. */
xiaotai_err_t xiaotai_engine_theme_compact_init(void);

#ifdef __cplusplus
}
#endif
