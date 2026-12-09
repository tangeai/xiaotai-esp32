// SPDX-License-Identifier: MIT
#pragma once
/* A caption longer than its box, read a page at a time.
 *
 * A conversation's caption is what is being said ("AI：" and the sentence of
 * the answer being heard, or what the user says so far) and its box has room
 * for a line or two. Showing the latest lines loses the beginning (who speaks
 * and how the sentence starts); showing the first ones loses the rest. Here
 * the caption is laid out from its beginning into pages as high as the box: no
 * line begins with a closing mark or ends with an opening one, and the last
 * line of a page that more follows ends at its last pause (a phrase), so a
 * page stops where the voice does. The voice's time to say the caption, when
 * the caller knows it (xiaotai_view_t.duration_ms), is shared out among the
 * pages by their words (a speaker's label before "：" takes none); otherwise
 * a page stays up about as long as the assistant's voice takes to say it
 * (some 180 ms a character, as measured on its answers). Then the next one
 * comes; the last stays. A caption that grows
 * (the next sentence of the answer) keeps the page shown and goes on with
 * the new words as they are reached (new words on the page shown keep it up
 * as long as they take to say, though its own time is up); one that is
 * replaced (the other speaker, a corrected sentence before the page shown,
 * the first words after none) starts at its first page.
 *
 * The label holds the whole caption with a line break after every line, and
 * the box (its parent, which clips it) shows one page of it by moving it up:
 * a page change redraws the box, nothing else. A caption that fits is laid
 * out the same way and placed as the caller asks (at the top, in the middle
 * or at the bottom), so a caption looks the same whether it pages or not.
 *
 * LVGL objects cross this interface as void * (lv_obj_t *), so the header
 * needs no drawing library. Both functions are [ui]. */
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Where a first page shorter than the box stands in it. A later one always
 * stands at the top, the lines before it out of the box. */
typedef enum {
    XIAOTAI_THEME_LCD_CAPTION_TOP = 0,
    XIAOTAI_THEME_LCD_CAPTION_MIDDLE,
    XIAOTAI_THEME_LCD_CAPTION_BOTTOM,   /* on what is under the box */
} xiaotai_theme_lcd_caption_align_t;

/* Kept by the theme with the label, zeroed to begin with. */
typedef struct {
    uint32_t said, said_key;   /* the caption last set: its bytes, and them hashed */
    uint32_t key, from;        /* the page shown: the bytes of the label before it, hashed, and how many */
    uint32_t shown_ms;         /* since when it is shown (once `fresh` is clear) */
    uint32_t stay_ms;          /* how long it stays at least */
    uint32_t more_ms;          /* words the page shown just gained: it stays at least this long from the next tick */
    uint32_t pace;             /* the voice's time over the estimate, in 1/256 (0: the estimate) */
    uint32_t lines, rows, page;
    int32_t box;               /* height of the box, px */
    uint8_t align;             /* xiaotai_theme_lcd_caption_align_t */
    bool fresh;                /* put up since the last tick: its time starts there */
} xiaotai_theme_lcd_caption_t;

/* [ui] Lays `text` out into `label` (a label in its text font and line space,
 * as wide as its parent, the box, which is `width` pixels wide and `box`
 * high) and shows the page the caption is at. say_ms: how long the voice
 * takes to say `text` from now (the view's duration_ms); 0: not known. */
void xiaotai_theme_lcd_caption_set(xiaotai_theme_lcd_caption_t *caption, void *label, const char *text,
                                   int32_t width, int32_t box, xiaotai_theme_lcd_caption_align_t align,
                                   uint32_t say_ms);

/* [ui] From the theme's tick: turns to the next page once the one shown has
 * stayed its time. Returns the ms until it wants to be called again, 0 when
 * nothing is pending (one page, or the last; a new caption comes with a
 * render, after which the tick runs again). */
uint32_t xiaotai_theme_lcd_caption_tick(xiaotai_theme_lcd_caption_t *caption, void *label, uint32_t now_ms);

#ifdef __cplusplus
}
#endif
