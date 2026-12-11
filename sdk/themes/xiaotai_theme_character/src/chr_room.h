// SPDX-License-Identifier: MIT
#pragma once
/* Her own little room, on a page that has one (the build carries it behind her pack: tools/character/room.py):
 * one picture behind her and the desk in front of her, lit for the time of day by changing its colours.
 * One room at a time; see chr_room.c. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "chr.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A light: how far the desk lamp is up and the string of lights on (0..1), how far along the string is lit from
 * the left (0..1), the day's light indoors and the morning's (0..1). `painted`: the picture as it was painted, an
 * evening with everything on and the sky red, which none of the others is. */
typedef struct {
    float lamp, bulbs, upto, ambient, day;
    bool painted;
} chr_light_t;

/* The lights the room has a name for (chr_room_named()). */
typedef enum {
    CHR_LIGHT_PAINTED,      /* 晚霞: the picture as painted */
    CHR_LIGHT_DARK,         /* 天黑无灯: nothing on, the window's blue */
    CHR_LIGHT_LAMP,         /* 台灯 */
    CHR_LIGHT_EVENING,      /* 台灯加串灯 */
    CHR_LIGHT_LATE,         /* 深夜暗档: the lamp low, the string half */
    CHR_LIGHT_MORNING,      /* 晨光 */
    CHR_LIGHT_DAY,          /* 白天 */
    CHR_LIGHT_COUNT
} chr_light_name_t;
extern const chr_light_t chr_lights[CHR_LIGHT_COUNT];
extern const char *const chr_light_names[CHR_LIGHT_COUNT];

/* Reads up to CHR_ROOM_PIECE bytes at `at` of the medium; NULL when it cannot. `reader` is 0 for the UI task (which
 * also opens the room) and 1 for the helper that paints with it: each has a buffer of its own (in internal RAM, where
 * the flash driver reads to without a buffer of its own), and what is returned stays there until that reader reads
 * again. */
enum { CHR_ROOM_PIECE = 1024, CHR_ROOM_READERS = 2 };
typedef const uint8_t *(*chr_room_read_t)(void *ctx, unsigned reader, uint32_t at, size_t bytes);

/* [ui] The room at `at` of the medium (it says how long it is), for a page `width` x `height`; false when there is
 * none or it is not whole (no room is then drawn). Reads all of it once, to check it. */
bool chr_room_open(chr_room_read_t read, void *ctx, uint32_t at, uint16_t width, uint16_t height);
void chr_room_close(void);
bool chr_room_ready(void);
/* The row of the desk's top edge: she is drawn above it only. */
int16_t chr_room_desk_y(void);
/* Where the room has its lamp (the middle of its glow) and its window (left of window_x1, above window_y1), for a finger
 * that taps them. False: no room. */
typedef struct { int16_t lamp_x, lamp_y, window_x1, window_y1; } chr_room_spots_t;
bool chr_room_spots(chr_room_spots_t *out);

/* [painters] The room over all of a target; returns the pixels written. Rows are read from the medium as they are
 * drawn (or from memory, chr_room_keep()). */
uint32_t chr_room_paint(const chr_target_t *target, unsigned painter);

/* [ui] Go to a light in `steps` steps (1: at once), at most one every `step_ms`. `whenever`: a step is taken when it
 * is due; otherwise only while she is still (a step redraws the whole page, and is not seen as a change of colour
 * while she moves). */
void chr_room_light(const chr_light_t *to, unsigned steps, uint32_t step_ms, bool whenever);
/* [ui] At once (chr_room_step() then says the page is to be drawn again). A light the room is already going to is
 * left as it goes, by either; one step that may come whenever is at once. */
void chr_room_light_now(const chr_light_t *to);
/* The light the room is going to (or is at). */
chr_light_t chr_room_target(void);
/* Which of chr_lights the room is lit by, or going to (a step of it may still be due); -1 another light. */
int chr_room_target_named(void);
bool chr_room_changing(void);
/* [ui] Time passes; `still`: she drew nothing in this step. True when the light took a step: all of the page is to
 * be drawn again. */
bool chr_room_step(uint32_t dt_ms, bool still);

/* What the days bring to her room (08: 季节和节日): the window's outside in the season's colours (spring a little pink,
 * summer bright, autumn golden, winter a cold blue), the moon in it at night (full and larger at the Mid-Autumn
 * Festival), a few flakes of snow falling outside on a winter night, a 福 on the glass at the Spring Festival, a little
 * tree on her bookshelf at Christmas. A room without these (an older room.dat) has none of them. */
typedef enum { CHR_SPRING, CHR_SUMMER, CHR_AUTUMN, CHR_WINTER, CHR_SEASONS } chr_season_t;
typedef struct {
    uint8_t season;         /* chr_season_t */
    int8_t moon;            /* the moon's age in days (0, new .. 15, full .. 29); -1: no moon */
    bool big_moon;          /* the Mid-Autumn Festival's: full, and larger */
    bool snow;              /* snow falls (only seen at night) */
    bool fu;                /* the 福 on the window */
    bool tree;              /* the little tree on the bookshelf */
} chr_room_days_t;
extern const char *const chr_season_names[CHR_SEASONS];
/* The day's (days since 1970-01-01, local; < 0: not known, nothing of the kind): its season, the moon's age, the
 * holidays as the clock page names them (xiaotai_theme_lcd_holiday()). Snow on every winter day; the 福 from the day
 * before 除夕 to 元宵节; the tree from the 20th to the 26th of December. */
void chr_room_calendar(int32_t day, chr_room_days_t *out);
/* A date as days since 1970-01-01; and a day's holiday: the clock page's (xiaotai_theme_lcd_holiday()), or 平安夜 and
 * 圣诞节, which it has not. */
int32_t chr_day_of(int year, int month, int date);
const char *chr_holiday(int32_t day);
/* [ui] The days the room shows from now on; a change draws all of the page again (chr_room_step()). */
void chr_room_days(const chr_room_days_t *days);
chr_room_days_t chr_room_days_now(void);
/* Whether the room has its window's outside (and so seasons, the moon and snow), and its 福 and tree. */
bool chr_room_has_outside(void);
/* [ui] Snow falling for `dt_ms`: the parts of the page to draw again, where flakes were and are (at most `max`, a
 * few times a second); none when no snow is seen. */
size_t chr_room_snow(uint32_t dt_ms, chr_rect_t *rects, size_t max);
/* Whether snow is seen falling outside now. */
bool chr_room_snowing(void);
/* Whether the moon is in the window now (the days have one and it is night outside), and where; for a finger that
 * taps the window and her lines about it. */
bool chr_room_moon(int16_t *x, int16_t *y);

/* Bench: keep the rows behind her in memory (from x0 to x1 of every row) instead of reading them as they are drawn;
 * x0 > x1 frees them. Done in the next chr_room_step(). */
void chr_room_keep(int16_t x0, int16_t x1);
/* Bench: how long drawing has taken since the last reading, and how much of it. */
typedef struct {
    uint32_t paints, pixels, paint_us, paint_max_us, read_us, reads, steps, step_us, kept_bytes, resident_bytes;
    uint32_t flakes;            /* snow: the rects of flakes drawn again since the last reading */
} chr_room_info_t;
void chr_room_info(chr_room_info_t *out, bool reset);

#ifdef __cplusplus
}
#endif
