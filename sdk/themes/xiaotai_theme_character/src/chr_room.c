// SPDX-License-Identifier: MIT
/* Her own little room: a window on the left, a shelf with a string of lights on the right, a desk across the bottom
 * with a lamp on it, and the bare wall between, where she sits.
 *
 * It is one picture (tools/character/room.py says how it is made): one byte a pixel and a palette, 0.6 MB, which
 * stays where the build put it, behind her pack, and is read a row at a time as it is drawn. In memory are only the
 * palette and a few rows of weights (about 30 KB with what is worked out from them).
 *
 * The light is never painted again. Each light (the picture as painted, dark, the lamp, the lamp and the string,
 * late at night, the morning, the day) is the same picture with other colours, worked out the way the mock-ups of
 * 08-事件循环 did it (event_mock.py, room_light()):
 *
 *   - every colour of the palette is darkened towards night and lightened by the lamp and the day, channel by
 *     channel, and turned towards the morning;
 *   - the lamp's glow, a round warm spot about the lamp, is added where the picture's two rows of weights say;
 *   - the bulbs of the string keep their painted colour by their own weights, from the left as far as it is lit;
 *   - the window's outside turns to the morning sky by its weights.
 *
 * All of it is linear in those weights, so one light becomes another in a few steps, each a mix of the two (a change
 * of light is a few changes of colour, never a fade over many frames). Each step draws the whole page again (about
 * 60 ms), so the slow ones are taken while she is still.
 *
 * Drawing a row: its indices, then a table of 16 levels of the glow for each index (the level from the two weights
 * at that pixel, dithered), then the bulbs and the window where they are, worked out pixel by pixel.
 *
 * What the days bring (a room.dat with its extras, chr_room_days()): the panes of the window, where the world outside
 * shows, are a mask of their own. There each colour is part sky and part the rest (the trees, the houses), by how
 * bright it is: the rest is lit for the hour (dark and blue at night, plain by day), the sky is the hour's sky row by
 * row, as much brighter or darker than it as the painted colour was than the painted sky (the clouds stay); and all of
 * it in the season's colours. The houses' lit windows, low on the right, are warm lights at night. Over the sky the
 * moon in its phase; over all of it a few flakes of snow on a winter night, a few rectangles of the page drawn again a
 * few times a second; then the things the days put in the room (the 福 on the glass, the tree on the shelf), pictures
 * lit as the room is. */
#include "chr_room.h"

#include <math.h>
#include <stdatomic.h>
#include <string.h>
#include "xiaotai/port/mem.h"
#include "xiaotai/port/os.h"
#include "xiaotai/theme_lcd.h"

/* Opening the room and keeping its rows are the UI task's, outside painting: they read with its painter's buffer. */
enum { HEAD = 64, VERSION = 1, LEVELS = 16, PIECE = CHR_ROOM_PIECE, OTHER = 0 };
/* The extras: their head; the most of them that is read; the things (room.py's kinds); the flakes of snow, how often
 * they move; the moon's age at which it is seen. */
enum { EXTRAS_HEAD = 16, EXTRAS_MOST = 256 * 1024, THINGS = 4, KIND_FU = 1, KIND_TREE = 2, KIND_TOWN = 3 };
enum { FLAKES = 12, SNOW_MS = 100, MOON_FIRST = 2, MOON_LAST = 27 };

const chr_light_t chr_lights[CHR_LIGHT_COUNT] = {
    [CHR_LIGHT_PAINTED] = {.lamp = 1.0f, .bulbs = 1.0f, .upto = 1.0f, .painted = true},
    [CHR_LIGHT_DARK] = {.upto = 1.0f},
    [CHR_LIGHT_LAMP] = {.lamp = 1.0f, .upto = 1.0f},
    [CHR_LIGHT_EVENING] = {.lamp = 1.0f, .bulbs = 1.0f, .upto = 1.0f},
    [CHR_LIGHT_LATE] = {.lamp = 0.35f, .bulbs = 0.5f, .upto = 1.0f},
    [CHR_LIGHT_MORNING] = {.upto = 1.0f, .day = 1.0f},
    [CHR_LIGHT_DAY] = {.upto = 1.0f, .ambient = 1.0f},
};
const char *const chr_light_names[CHR_LIGHT_COUNT] = {"PAINTED", "DARK", "LAMP", "EVENING", "LATE", "MORNING", "DAY"};
const char *const chr_season_names[CHR_SEASONS] = {"spring", "summer", "autumn", "winter"};

/* A season's colours, for the outside: c' = mul (lum + sat (c - lum)) + add (lum: the mean of the channels; add as
 * much as the outside is light). Spring a little pink, summer bright, autumn golden, winter a cold blue. The day's sky
 * is the season's own, top and bottom, not graded: spring soft, summer deep, autumn high and clear, winter pale. */
typedef struct {
    float mul[3], sat, add[3];
    float sky_top[3], sky_low[3];
} season_t;
static const season_t seasons[CHR_SEASONS] = {
    [CHR_SPRING] = {{1.05f, 0.97f, 1.02f}, 1.0f, {8.0f, 0.0f, 5.0f}, {124, 172, 234}, {222, 226, 244}},
    [CHR_SUMMER] = {{1.06f, 1.08f, 1.04f}, 1.18f, {4.0f, 6.0f, 2.0f}, {62, 142, 236}, {178, 218, 250}},
    [CHR_AUTUMN] = {{1.10f, 1.0f, 0.80f}, 1.06f, {10.0f, 4.0f, -6.0f}, {70, 130, 220}, {200, 222, 242}},
    [CHR_WINTER] = {{0.90f, 0.98f, 1.12f}, 0.72f, {0.0f, 3.0f, 12.0f}, {150, 176, 206}, {216, 222, 232}},
};

/* What a light makes of each colour of the palette (0..255 a channel), and the rest of it. */
typedef struct {
    int16_t base[256][3];       /* the colour itself */
    int16_t bulb[256][3];       /* what a bulb's own light adds, at its full weight */
    int16_t window[256][3];     /* what the morning outside the window adds, at its full weight, less the sky */
    float glow[3];              /* the lamp's glow at the middle of its spot */
    float sky;                  /* how much of the morning sky shows in the window */
    float upto;                 /* the string is lit left of this column */
    float tint[3];              /* her colours, as the room's light makes them */
    float outdoor[4];           /* outside: how much it is as painted, the night, the dawn, the day */
    float thing[3];             /* what a thing in the room (the 福, the tree) is lit by, a channel */
} tables_t;

/* What the days bring (the extras): the outside, the moon in it, the things, the snow. */
typedef struct {
    uint16_t kind;
    int16_t x, y, w, h;
    const uint16_t *pixels;     /* RGB565 */
    const uint8_t *alpha;
} thing_t;
typedef struct {
    float x, y, base, fall, sway, phase, size;   /* drawn at x, y; x swings about base */
} flake_t;
typedef struct {
    int16_t x, y, w, h, stride;                 /* the outside's rectangle; bytes a row of its mask */
    int16_t moon_x, moon_y, moon_r, city_x, city_y;
    const uint8_t *mask;
    thing_t things[THINGS];
    unsigned thing_count;
    thing_t town;                               /* where the houses are (alpha only; w 0: none) */
    int16_t town_colour[256][3];                /* a house's colours under the light now, less its sky (not graded) */
    uint8_t sky[256];                           /* how much of each colour of the palette is sky, 0..255 */
    uint8_t ratio[256];                         /* its brightness against the painted sky's, 1/128 */
    uint8_t lamp[256];                          /* how much of it is a lit window (warm and bright), 0..255 */
    int16_t colour[256][3];                     /* under the light now: each colour less its sky, in the season's */
    uint16_t share[256];                        /* the sky's share of it (the hour's sky row by row), 1/256 */
    flake_t flakes[FLAKES];
    uint32_t snow_ms, seed;
    bool snowing;                               /* the flakes are drawn */
    uint32_t bytes;                             /* this, with the extras as read */
    uint32_t words[];                           /* the extras as read */
} outside_t;

static struct {
    bool ready;
    chr_room_read_t read;
    void *ctx;
    uint32_t at;                    /* the room on the medium */
    uint32_t pixels_at;             /* its pixels */
    uint16_t width, height, desk_y, lamp_x, lamp_y, bulbs_x, bulbs_y, bulbs_w, bulbs_h, bulbs_left, bulbs_right;
    uint8_t palette[256][3];
    uint8_t *lamp_wx, *lamp_wy, *window_wx, *window_wy, *bulbs;
    int16_t window_x1, window_y1;   /* where the window's weights end */
    tables_t *from, *to, *now;
    uint16_t (*lut)[256];           /* LEVELS tables of the glow */
    bool glowing;
    chr_light_t target;
    unsigned steps, step;
    uint32_t step_ms, since_ms;
    bool whenever, dirty;           /* dirty: a light was set at once, and the page is yet to be drawn again */
    uint8_t *kept;                  /* rows behind her in memory (chr_room_keep()) */
    int16_t kept_x0, kept_x1;
    atomic_int keep_x0, keep_x1;    /* asked for by the bench */
    atomic_bool keep_asked;
    atomic_uint paints, pixels, paint_us, paint_max_us, read_us, reads;
    uint32_t steps_taken, step_us;
    outside_t *x;                   /* NULL: the room has no extras */
    chr_room_days_t days;
    atomic_uint flake_rects;
} r;

/* Her colours: three tables for the three channels of an RGB565 word (chr_tint). */
static uint16_t tint_table[32 + 64 + 32];

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static int clampi(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static uint16_t rgb565(int cr, int cg, int cb)
{
    return (uint16_t)((clampi(cr) >> 3) << 11 | (clampi(cg) >> 2) << 5 | clampi(cb) >> 3);
}
static float minf(float a, float b) { return a < b ? a : b; }
static float maxf(float a, float b) { return a > b ? a : b; }

static void count_add(atomic_uint *counter, unsigned v) { atomic_fetch_add_explicit(counter, v, memory_order_relaxed); }

/* Reads any length through the medium's pieces. */
static bool read_all(uint32_t at, void *to, size_t bytes, uint32_t *crc)
{
    uint8_t *out = to;
    while (bytes) {
        const size_t some = bytes < PIECE ? bytes : PIECE;
        const uint8_t *piece = r.read(r.ctx, OTHER, at, some);
        if (!piece) return false;
        if (crc) *crc = chr_crc32(*crc, piece, some);
        if (out) {
            memcpy(out, piece, some);
            out += some;
        }
        at += (uint32_t)some;
        bytes -= some;
    }
    return true;
}

static void forget(void)
{
    xiaotai_mem_free(r.lamp_wx);
    xiaotai_mem_free(r.from);
    xiaotai_mem_free(r.lut);
    xiaotai_mem_free(r.kept);
    xiaotai_mem_free(r.x);
    chr_tint = NULL;
    const chr_room_days_t days = r.days;
    memset(&r, 0, sizeof(r));
    r.days = days;
}

/* ----------------------------------------------------------------- light */

static void tables_for(const chr_light_t *l, tables_t *t)
{
    /* event_mock.py: night = ROOM x NIGHT, lit = ROOM x LIT; the lamp lifts night towards lit, the day all the way
     * to the room; the morning is the room a little paler and bluer, its window the dawn sky. */
    static const float night[3] = {0.20f, 0.23f, 0.40f}, lit[3] = {0.36f, 0.40f, 0.60f}, morning[3] = {1.02f, 1.03f, 1.08f},
                       glow[3] = {0.55f, 0.36f, 0.14f}, grade[3] = {1.03f, 0.98f, 0.93f};
    const float lamp = minf(1.0f, l->lamp), day = l->day;
    for (int i = 0; i < 256; ++i) {
        const float c[3] = {r.palette[i][0], r.palette[i][1], r.palette[i][2]};
        const float lum = (c[0] + c[1] + c[2]) / 3.0f;
        for (int k = 0; k < 3; ++k) {
            if (l->painted) {
                t->base[i][k] = (int16_t)c[k];
                t->bulb[i][k] = t->window[i][k] = 0;
                continue;
            }
            const float m = night[k] + (lit[k] - night[k]) * 0.9f * lamp + (1.0f - lit[k]) * l->ambient;
            const float a = c[k] * m, dawn = (c[k] * 0.82f + lum * 0.18f) * morning[k];
            t->base[i][k] = (int16_t)lroundf((1.0f - day) * a + day * dawn);
            t->bulb[i][k] = (int16_t)lroundf((1.0f - day) * (c[k] - a) * l->bulbs);
            t->window[i][k] = (int16_t)lroundf(day * (0.4f * c[k] - dawn));
        }
    }
    const float dim = l->painted ? 1.0f : minf(1.0f, 0.55f + 0.45f * maxf(lamp, maxf(l->ambient, day)));
    for (int k = 0; k < 3; ++k) {
        t->glow[k] = l->painted ? 0.0f : (1.0f - day) * 0.9f * lamp * glow[k] * 255.0f;
        t->tint[k] = grade[k] * dim;
    }
    t->sky = l->painted ? 0.0f : 0.6f * day;
    t->upto = (float)r.bulbs_left + (float)(r.bulbs_right - r.bulbs_left) * minf(1.0f, maxf(0.0f, l->upto));
    /* Outside: the morning is the dawn, a day's light (without the morning's) the day, the rest the night. A thing in
     * the room is lit as the colours of the room are (a colour of the middle). */
    const float dawn = minf(1.0f, day), sun = minf(1.0f, l->ambient) * (1.0f - dawn);
    t->outdoor[0] = l->painted ? 1.0f : 0.0f;
    t->outdoor[1] = l->painted ? 0.0f : maxf(0.0f, 1.0f - dawn - sun);
    t->outdoor[2] = l->painted ? 0.0f : dawn;
    t->outdoor[3] = l->painted ? 0.0f : sun;
    for (int k = 0; k < 3; ++k)
        t->thing[k] = l->painted ? 1.0f
                                 : (1.0f - day) * (night[k] + (lit[k] - night[k]) * 0.9f * lamp + (1.0f - lit[k]) * l->ambient) +
                                       day * morning[k] * 0.9f;
}

static void mix_tables(const tables_t *a, const tables_t *b, float f, tables_t *out)
{
    for (int i = 0; i < 256; ++i)
        for (int k = 0; k < 3; ++k) {
            out->base[i][k] = (int16_t)lroundf((float)a->base[i][k] + (float)(b->base[i][k] - a->base[i][k]) * f);
            out->bulb[i][k] = (int16_t)lroundf((float)a->bulb[i][k] + (float)(b->bulb[i][k] - a->bulb[i][k]) * f);
            out->window[i][k] = (int16_t)lroundf((float)a->window[i][k] + (float)(b->window[i][k] - a->window[i][k]) * f);
        }
    for (int k = 0; k < 3; ++k) {
        out->glow[k] = a->glow[k] + (b->glow[k] - a->glow[k]) * f;
        out->tint[k] = a->tint[k] + (b->tint[k] - a->tint[k]) * f;
    }
    out->sky = a->sky + (b->sky - a->sky) * f;
    out->upto = b->upto;
    for (int k = 0; k < 4; ++k) out->outdoor[k] = a->outdoor[k] + (b->outdoor[k] - a->outdoor[k]) * f;
    for (int k = 0; k < 3; ++k) out->thing[k] = a->thing[k] + (b->thing[k] - a->thing[k]) * f;
}

/* ----------------------------------------------------------------- outside */

static float clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

static void grade(const season_t *s, const float c[3], float lift, float out[3])
{
    const float lum = (c[0] + c[1] + c[2]) / 3.0f;
    for (int k = 0; k < 3; ++k) out[k] = s->mul[k] * (lum + s->sat * (c[k] - lum)) + s->add[k] * lift;
}

/* The outside's colours under the light now (r.now), in the season's. */
static void outside_for(const tables_t *t)
{
    outside_t *x = r.x;
    if (!x) return;
    /* What the rest of the outside (not its sky) is at night, at dawn, a channel of its colour; by day, of its
     * brightness (the painted outside is an evening's, all purple). */
    static const float night[3] = {0.20f, 0.23f, 0.40f}, dawn[3] = {0.92f, 0.86f, 0.88f}, day[3] = {1.08f, 1.18f, 0.98f},
                       house_day[3] = {1.04f, 1.0f, 0.95f};
    const season_t *s = &seasons[r.days.season < CHR_SEASONS ? r.days.season : CHR_SPRING];
    const float *w = t->outdoor, lift = w[0] + w[2] + w[3] + 0.3f * w[1];
    for (int i = 0; i < 256; ++i) {
        const float c[3] = {r.palette[i][0], r.palette[i][1], r.palette[i][2]}, lum = (c[0] + c[1] + c[2]) / 3.0f;
        const float sky = (float)x->sky[i] / 255.0f;
        float rest[3], graded[3];
        for (int k = 0; k < 3; ++k) {
            const float ground = w[0] * c[k] + w[1] * c[k] * night[k] + w[2] * c[k] * dawn[k] + w[3] * lum * day[k];
            rest[k] = (1.0f - sky) * ground + sky * w[0] * c[k];
        }
        grade(s, rest, lift, graded);
        for (int k = 0; k < 3; ++k) x->colour[i][k] = (int16_t)lroundf(graded[k]);
        /* A house: by day a plain warm grey of its brightness, in no season's colours. */
        for (int k = 0; k < 3; ++k) {
            const float ground = w[0] * c[k] + w[1] * c[k] * night[k] + w[2] * c[k] * dawn[k] + w[3] * lum * house_day[k];
            x->town_colour[i][k] = (int16_t)lroundf((1.0f - sky) * ground + sky * w[0] * c[k]);
        }
        x->share[i] = (uint16_t)lroundf(sky * (1.0f - w[0]) * (float)x->ratio[i] * 2.0f);
    }
}

/* The hour's sky in a row of the outside (or the houses' lights), in the season's colours (without its offset,
 * which is in the colours); by day the season's own sky. The lights stay warm in every season. */
static void sky_row(const tables_t *t, int y, bool city, int out[3])
{
    static const float night_top[3] = {14, 20, 50}, night_low[3] = {40, 50, 94}, dawn_top[3] = {168, 196, 230},
                       dawn_low[3] = {255, 212, 176}, lights[3] = {236, 180, 116};
    const outside_t *x = r.x;
    const season_t *s = &seasons[r.days.season < CHR_SEASONS ? r.days.season : CHR_SPRING];
    const float q = clamp01((float)(y - x->y) / (float)x->h);
    float c[3], graded[3];
    for (int k = 0; k < 3; ++k)
        c[k] = (city ? 0.0f : t->outdoor[1] * (night_top[k] + (night_low[k] - night_top[k]) * q)) +
               t->outdoor[2] * (dawn_top[k] + (dawn_low[k] - dawn_top[k]) * q);
    grade(s, c, 0.0f, graded);
    for (int k = 0; k < 3; ++k)
        out[k] = (int)lroundf(graded[k] + (city ? t->outdoor[1] * lights[k] : 0.0f) +
                              t->outdoor[3] * (s->sky_top[k] + (s->sky_low[k] - s->sky_top[k]) * q));
}

/* The tables the painters use, from r.now. */
static void apply(void)
{
    const tables_t *t = r.now;
    r.glowing = t->glow[0] > 0.5f || t->glow[1] > 0.5f || t->glow[2] > 0.5f;
    for (int level = 0; level < (r.glowing ? LEVELS : 1); ++level) {
        const float g = (float)level / (float)(LEVELS - 1);
        for (int i = 0; i < 256; ++i)
            r.lut[level][i] = rgb565(t->base[i][0] + (int)lroundf(g * t->glow[0]), t->base[i][1] + (int)lroundf(g * t->glow[1]),
                                     t->base[i][2] + (int)lroundf(g * t->glow[2]));
    }
    /* Her colours: each channel of a picture's RGB565 word, scaled, in its place. */
    const bool plain = fabsf(t->tint[0] - 1.0f) < 0.004f && fabsf(t->tint[1] - 1.0f) < 0.004f && fabsf(t->tint[2] - 1.0f) < 0.004f;
    for (int v = 0; v < 32; ++v) {
        tint_table[v] = (uint16_t)((int)minf(31.0f, lroundf((float)v * t->tint[0])) << 11);
        tint_table[96 + v] = (uint16_t)minf(31.0f, lroundf((float)v * t->tint[2]));
    }
    for (int v = 0; v < 64; ++v) tint_table[32 + v] = (uint16_t)((int)minf(63.0f, lroundf((float)v * t->tint[1])) << 5);
    chr_tint = plain ? NULL : tint_table;
    outside_for(t);
}

static bool same(const chr_light_t *a, const chr_light_t *b)
{
    return a->lamp == b->lamp && a->bulbs == b->bulbs && a->upto == b->upto && a->ambient == b->ambient &&
           a->day == b->day && a->painted == b->painted;
}

void chr_room_light_now(const chr_light_t *to)
{
    if (!r.ready || !to) return;
    tables_for(to, r.now);
    r.target = *to;
    r.step = r.steps;
    apply();
    ++r.steps_taken;
    r.dirty = true;
}

void chr_room_light(const chr_light_t *to, unsigned steps, uint32_t step_ms, bool whenever)
{
    if (!r.ready || !to) return;
    /* Going there already: only a change asked to be sooner (at once, or whatever she does) takes over. */
    const bool at_once = steps <= 1U && whenever;
    if (same(to, &r.target) && (r.step >= r.steps || (!at_once && (!whenever || r.whenever)))) return;
    if (at_once) {
        chr_room_light_now(to);
        return;
    }
    *r.from = *r.now;
    tables_for(to, r.to);
    r.target = *to;
    r.steps = steps ? steps : 1U;
    r.step = 0;
    r.step_ms = step_ms;
    r.since_ms = step_ms;           /* the first step is due at once */
    r.whenever = whenever;
}

chr_light_t chr_room_target(void) { return r.target; }

int chr_room_target_named(void)
{
    for (int i = 0; i < CHR_LIGHT_COUNT; ++i)
        if (same(&chr_lights[i], &r.target)) return i;
    return -1;
}
bool chr_room_changing(void) { return r.ready && r.step < r.steps; }

static bool keep(int16_t x0, int16_t x1);

bool chr_room_step(uint32_t dt_ms, bool still)
{
    if (r.ready && atomic_exchange(&r.keep_asked, false))
        (void)keep((int16_t)atomic_load(&r.keep_x0), (int16_t)atomic_load(&r.keep_x1));
    if (r.dirty) {
        r.dirty = false;
        return true;
    }
    if (!r.ready || r.step >= r.steps) return false;
    r.since_ms += dt_ms;
    if (r.since_ms < r.step_ms || (!r.whenever && !still)) return false;
    const int64_t began = xiaotai_time_us();
    r.since_ms = 0;
    ++r.step;
    mix_tables(r.from, r.to, (float)r.step / (float)r.steps, r.now);
    apply();
    ++r.steps_taken;
    r.step_us = (uint32_t)(xiaotai_time_us() - began);
    return true;
}

/* ----------------------------------------------------------------- open */

int16_t chr_room_desk_y(void) { return r.ready ? (int16_t)r.desk_y : INT16_MAX; }

bool chr_room_spots(chr_room_spots_t *out)
{
    if (!r.ready) return false;
    out->lamp_x = (int16_t)r.lamp_x;
    out->lamp_y = (int16_t)r.lamp_y;
    out->window_x1 = r.window_x1;
    out->window_y1 = r.window_y1;
    return true;
}
bool chr_room_ready(void) { return r.ready; }

static uint32_t next_random(outside_t *x)
{
    x->seed ^= x->seed << 13;
    x->seed ^= x->seed >> 17;
    x->seed ^= x->seed << 5;
    return x->seed;
}
static float random01(outside_t *x) { return (float)(next_random(x) >> 8) / 16777216.0f; }

/* A flake anew, anywhere across the outside, at `y`. */
static void flake_anew(outside_t *x, flake_t *f, float y)
{
    f->base = (float)x->x + random01(x) * (float)x->w;
    f->y = y;
    f->fall = 14.0f + 16.0f * random01(x);
    f->sway = 1.0f + 2.5f * random01(x);
    f->phase = 6.2831853f * random01(x);
    f->size = 1.0f + 1.2f * random01(x);
    f->x = f->base + f->sway * sinf(f->phase);
}

/* The extras after the room's pixels (room.py), whole or not at all: the room is drawn without them. */
static void open_extras(uint32_t at, uint32_t bytes, uint32_t crc, const uint8_t *head)
{
    const int16_t ox = (int16_t)u16(head + 30), oy = (int16_t)u16(head + 32), ow = (int16_t)u16(head + 34),
                  oh = (int16_t)u16(head + 36);
    if (bytes < EXTRAS_HEAD || bytes > EXTRAS_MOST || ow <= 0 || oh <= 0 || ox < 0 || oy < 0 || ox + ow > r.width ||
        oy + oh > r.height)
        return;
    outside_t *x = xiaotai_mem_alloc(XIAOTAI_MEM_BULK, sizeof(outside_t) + ((bytes + 3U) & ~3U));
    if (!x) return;
    memset(x, 0, sizeof(*x));
    uint8_t *data = (uint8_t *)x->words;
    uint32_t sum = 0;
    if (!read_all(at, data, bytes, &sum) || sum != crc) {
        xiaotai_mem_free(x);
        return;
    }
    x->bytes = (uint32_t)sizeof(outside_t) + bytes;
    x->x = ox;
    x->y = oy;
    x->w = ow;
    x->h = oh;
    x->stride = (int16_t)((ow + 7) / 8);
    x->moon_x = (int16_t)u16(data);
    x->moon_y = (int16_t)u16(data + 2);
    x->moon_r = (int16_t)u16(data + 4);
    x->city_x = (int16_t)u16(data + 6);
    x->city_y = (int16_t)u16(data + 8);
    const unsigned things = u16(data + 10);
    uint32_t next = EXTRAS_HEAD + (uint32_t)x->stride * (uint32_t)oh;
    if (next > bytes || x->moon_r <= 0) {
        xiaotai_mem_free(x);
        return;
    }
    x->mask = data + EXTRAS_HEAD;
    next = (next + 3U) & ~3U;
    for (unsigned n = 0; n < things && x->thing_count < THINGS; ++n) {
        if (next + 12U > bytes) break;
        const uint8_t *p = data + next;
        thing_t th = {.kind = u16(p), .x = (int16_t)u16(p + 2), .y = (int16_t)u16(p + 4), .w = (int16_t)u16(p + 6),
                      .h = (int16_t)u16(p + 8)};
        const bool town = th.kind == KIND_TOWN;     /* (no pixels, only how much is a house) */
        const uint32_t area = (uint32_t)th.w * (uint32_t)th.h, size = 12U + (((town ? 1U : 3U) * area + 3U) & ~3U);
        if (th.w <= 0 || th.h <= 0 || th.x < 0 || th.y < 0 || th.x + th.w > r.width || th.y + th.h > r.height ||
            next + size > bytes)
            break;
        th.pixels = town ? NULL : (const uint16_t *)(const void *)(p + 12);
        th.alpha = town ? p + 12 : p + 12 + 2U * area;
        if (town) x->town = th;
        else x->things[x->thing_count++] = th;
        next += size;
    }
    /* A colour is sky as much as it is bright (the painted sky is light; the trees and the houses are not). */
    for (int i = 0; i < 256; ++i) {
        const float lum = ((float)r.palette[i][0] + (float)r.palette[i][1] + (float)r.palette[i][2]) / 3.0f;
        const float t = clamp01((lum - 150.0f) / 22.0f);
        x->sky[i] = (uint8_t)lroundf(255.0f * t * t * (3.0f - 2.0f * t));
        x->ratio[i] = (uint8_t)minf(255.0f, lroundf(lum / 195.0f * 128.0f));
        const float warm = clamp01(((float)r.palette[i][0] - (float)r.palette[i][2] - 50.0f) / 40.0f) *
                           clamp01(((float)r.palette[i][1] - (float)r.palette[i][2] - 15.0f) / 30.0f);
        x->lamp[i] = (uint8_t)lroundf(255.0f * warm * clamp01((lum - 140.0f) / 40.0f));
    }
    x->seed = 0x2545F491U;
    for (unsigned f = 0; f < FLAKES; ++f) flake_anew(x, &x->flakes[f], (float)oy + random01(x) * (float)oh);
    r.x = x;
}

bool chr_room_open(chr_room_read_t read, void *ctx, uint32_t at, uint16_t width, uint16_t height)
{
    forget();
    if (!read) return false;
    r.read = read;
    r.ctx = ctx;
    uint8_t head[HEAD];
    if (!read_all(at, head, sizeof(head), NULL) || memcmp(head, "XTRM", 4) || u16(head + 4) != VERSION || u16(head + 6) != HEAD)
        return false;
    r.width = u16(head + 8);
    r.height = u16(head + 10);
    r.desk_y = u16(head + 12);
    r.lamp_x = u16(head + 14);
    r.lamp_y = u16(head + 16);
    r.bulbs_x = u16(head + 18);
    r.bulbs_y = u16(head + 20);
    r.bulbs_w = u16(head + 22);
    r.bulbs_h = u16(head + 24);
    r.bulbs_left = u16(head + 26);
    r.bulbs_right = u16(head + 28);
    const uint32_t body = u32(head + 56), crc = u32(head + 60);
    const size_t w = r.width, h = r.height, tables = 2U * (w + h) + (size_t)r.bulbs_w * r.bulbs_h;
    if (r.width != width || r.height != height || r.desk_y > h || r.bulbs_x + r.bulbs_w > w || r.bulbs_y + r.bulbs_h > h ||
        body != 768U + tables + w * h || w > PIECE) {
        forget();
        return false;
    }
    /* All of it once: a room cut short or changed is not drawn. */
    uint32_t sum = 0;
    r.lamp_wx = xiaotai_mem_alloc(XIAOTAI_MEM_BULK, tables);
    r.from = xiaotai_mem_alloc(XIAOTAI_MEM_BULK, 3U * sizeof(tables_t));
    r.lut = xiaotai_mem_alloc(XIAOTAI_MEM_BULK, (size_t)LEVELS * sizeof(*r.lut));
    if (!r.lamp_wx || !r.from || !r.lut || !read_all(at + HEAD, r.palette, 768U, &sum) ||
        !read_all(at + HEAD + 768U, r.lamp_wx, tables, &sum) || !read_all(at + HEAD + 768U + (uint32_t)tables, NULL, w * h, &sum) ||
        sum != crc) {
        forget();
        return false;
    }
    r.read = read;
    r.ctx = ctx;
    r.at = at;
    r.lamp_wy = r.lamp_wx + w;
    r.window_wx = r.lamp_wy + h;
    r.window_wy = r.window_wx + w;
    r.bulbs = r.window_wy + h;
    r.pixels_at = at + HEAD + 768U + (uint32_t)tables;
    r.to = r.from + 1;
    r.now = r.from + 2;
    r.window_x1 = r.window_y1 = 0;
    for (size_t x = 0; x < w; ++x) if (r.window_wx[x]) r.window_x1 = (int16_t)(x + 1);
    for (size_t y = 0; y < h; ++y) if (r.window_wy[y]) r.window_y1 = (int16_t)(y + 1);
    const uint32_t more = u32(head + 38);
    if (more) open_extras(at + HEAD + body, more, u32(head + 42), head);
    r.ready = true;
    r.target = chr_lights[CHR_LIGHT_PAINTED];
    tables_for(&r.target, r.now);
    apply();
    r.steps = r.step = 0;
    return true;
}

void chr_room_close(void) { forget(); }

void chr_room_keep(int16_t x0, int16_t x1)
{
    atomic_store(&r.keep_x0, x0);
    atomic_store(&r.keep_x1, x1);
    atomic_store(&r.keep_asked, true);
}

static bool keep(int16_t x0, int16_t x1)
{
    xiaotai_mem_free(r.kept);
    r.kept = NULL;
    if (x0 < 0) x0 = 0;
    if (x1 >= (int16_t)r.width) x1 = (int16_t)(r.width - 1);
    if (x0 > x1) return true;
    const size_t w = (size_t)(x1 - x0 + 1);
    uint8_t *kept = xiaotai_mem_alloc(XIAOTAI_MEM_BULK, w * r.height);
    if (!kept) return false;
    for (uint16_t y = 0; y < r.height; ++y) {
        const uint8_t *row = r.read(r.ctx, OTHER, r.pixels_at + (uint32_t)y * r.width + (uint32_t)x0, w);
        if (!row) {
            xiaotai_mem_free(kept);
            return false;
        }
        memcpy(kept + (size_t)y * w, row, w);
    }
    r.kept_x0 = x0;
    r.kept_x1 = x1;
    r.kept = kept;
    return true;
}

/* ----------------------------------------------------------------- paint */

/* A 4 x 4 ordered dither for the glow's level, in 1/65536 of a level. */
static const uint16_t dither[4][4] = {{2048, 34816, 10240, 43008}, {51200, 18432, 59392, 26624},
                                      {14336, 47104, 6144, 38912}, {63488, 30720, 55296, 22528}};

/* One pixel with everything that falls on it. */
static uint16_t lit_pixel(const tables_t *t, uint8_t i, int x, int y, int bulb, int window, const int sky[3])
{
    int c[3] = {t->base[i][0], t->base[i][1], t->base[i][2]};
    const float g = r.glowing ? (float)(r.lamp_wx[x] * r.lamp_wy[y]) / 65025.0f : 0.0f;
    for (int k = 0; k < 3; ++k) {
        c[k] += (int)(g * t->glow[k]);
        c[k] += bulb * t->bulb[i][k] / 255;
        c[k] += window * (t->window[i][k] + sky[k]) / 255;
    }
    return rgb565(c[0], c[1], c[2]);
}

static void rgb_of(uint16_t c, int out[3])
{
    out[0] = (c >> 11) << 3 | c >> 13;
    out[1] = (c >> 5 & 63) << 2 | (c >> 9 & 3);
    out[2] = (c & 31) << 3 | (c >> 2 & 7);
}

static bool outside_at(const outside_t *x, int px, int y)
{
    const int m = px - x->x;
    return x->mask[(size_t)(y - x->y) * (size_t)x->stride + (size_t)(m >> 3)] >> (m & 7) & 1U;
}

/* The moon in a row of the outside, over its sky: its phase, a soft light about it, as much as it is night. */
static void moon_row(const tables_t *t, int y, int ax, int bx, int x0, const uint8_t *idx, uint16_t *out)
{
    static const float moon[3] = {252.0f, 246.0f, 226.0f}, halo[3] = {120.0f, 130.0f, 160.0f};
    const outside_t *x = r.x;
    const float night = t->outdoor[1];
    const int age = r.days.moon;
    if (night < 0.02f || age < MOON_FIRST || age > MOON_LAST) return;
    const float radius = r.days.big_moon ? 1.4f * (float)x->moon_r : (float)x->moon_r, reach = 3.0f * radius;
    const float dy = (float)(y - x->moon_y);
    if (fabsf(dy) > reach) return;
    /* Lit right of k x the disc's half width when it waxes, left of -k x it when it wanes (k = cos of its phase). */
    const float k = r.days.big_moon ? -1.0f : cosf(6.2831853f * (float)age / 29.53f), shown = 0.5f * (1.0f - k);
    const bool waxing = age < 15;
    const float half = sqrtf(maxf(0.0f, radius * radius - dy * dy));
    const int from = ax > (int)((float)x->moon_x - reach) ? ax : (int)((float)x->moon_x - reach);
    const int to = bx < (int)((float)x->moon_x + reach) + 1 ? bx : (int)((float)x->moon_x + reach) + 1;
    for (int px = from; px <= to; ++px) {
        if (!outside_at(x, px, y)) continue;
        const float sky = (float)x->sky[idx[px - x0]] / 255.0f;
        if (sky < 0.5f) continue;
        const float dx = (float)(px - x->moon_x), d = sqrtf(dx * dx + dy * dy);
        float lit = clamp01(radius + 0.5f - d);
        if (lit > 0.0f) lit *= waxing ? clamp01(dx - k * half + 0.5f) : clamp01(-k * half - dx + 0.5f);
        const float glow = 0.32f * shown * night * sky * expf(-maxf(0.0f, d - radius) / (0.55f * radius));
        lit *= night * sky;
        int c[3];
        rgb_of(out[px - x0], c);
        for (int ch = 0; ch < 3; ++ch) {
            const float v = (float)c[ch] + glow * halo[ch];
            c[ch] = (int)lroundf(v + (moon[ch] - v) * lit);
        }
        out[px - x0] = rgb565(c[0], c[1], c[2]);
    }
}

/* The flakes of snow in a row of the outside. */
static void flakes_row(int y, int ax, int bx, int x0, uint16_t *out)
{
    static const float flake[3] = {226.0f, 232.0f, 246.0f};
    const outside_t *x = r.x;
    if (!x->snowing) return;
    for (unsigned n = 0; n < FLAKES; ++n) {
        const flake_t *f = &x->flakes[n];
        const float dy = (float)y - f->y;
        if (fabsf(dy) > f->size + 1.0f) continue;
        const int from = (int)floorf(f->x - f->size - 1.0f), to = (int)ceilf(f->x + f->size + 1.0f);
        for (int px = from > ax ? from : ax; px <= (to < bx ? to : bx); ++px) {
            if (!outside_at(x, px, y)) continue;
            const float dx = (float)px - f->x, a = 0.9f * clamp01(f->size + 0.5f - sqrtf(dx * dx + dy * dy));
            if (a <= 0.0f) continue;
            int c[3];
            rgb_of(out[px - x0], c);
            out[px - x0] = rgb565(c[0] + (int)lroundf((flake[0] - (float)c[0]) * a), c[1] + (int)lroundf((flake[1] - (float)c[1]) * a),
                                  c[2] + (int)lroundf((flake[2] - (float)c[2]) * a));
        }
    }
}

/* A row of the outside, from ax to bx (in it): the hour's sky and the rest, the moon, the snow. */
static void outside_row(const tables_t *t, int y, int ax, int bx, int x0, const uint8_t *idx, uint16_t *out)
{
    const outside_t *x = r.x;
    int sky[3], city[3] = {0, 0, 0};
    sky_row(t, y, false, sky);
    const bool town = y >= x->city_y;
    if (town) sky_row(t, y, true, city);
    const thing_t *houses = &x->town;
    const uint8_t *house = houses->w && y >= houses->y && y < houses->y + houses->h
                               ? houses->alpha + (size_t)(y - houses->y) * (size_t)houses->w - houses->x : NULL;
    for (int px = ax; px <= bx; ++px) {
        if (!outside_at(x, px, y)) continue;
        const uint8_t i = idx[px - x0];
        /* In the houses' corner a warm bright colour is a lit window: the houses' lights at night, not the sky. */
        const int lamp = town && px >= x->city_x ? x->lamp[i] : 0, w = x->share[i];
        int s[3];
        for (int k = 0; k < 3; ++k) s[k] = sky[k] + ((city[k] - sky[k]) * lamp >> 8);
        const int16_t *c = x->colour[i];
        int16_t mixed[3];
        const int a = house && px >= houses->x && px < houses->x + houses->w ? house[px] : 0;
        if (a) {
            for (int k = 0; k < 3; ++k) mixed[k] = (int16_t)(c[k] + ((x->town_colour[i][k] - c[k]) * a >> 8));
            c = mixed;
        }
        out[px - x0] = rgb565(c[0] + (w * s[0] >> 8), c[1] + (w * s[1] >> 8), c[2] + (w * s[2] >> 8));
    }
    moon_row(t, y, ax, bx, x0, idx, out);
    flakes_row(y, ax, bx, x0, out);
}

static bool thing_shown(const thing_t *th)
{
    return th->kind == KIND_FU ? r.days.fu : th->kind == KIND_TREE ? r.days.tree : false;
}

/* The things the days put in the room, in a row, lit as the room is where they stand. */
static void things_row(const tables_t *t, int y, int x0, int x1, uint16_t *out)
{
    const outside_t *x = r.x;
    for (unsigned n = 0; n < x->thing_count; ++n) {
        const thing_t *th = &x->things[n];
        if (!thing_shown(th) || y < th->y || y >= th->y + th->h) continue;
        const int ax = x0 > th->x ? x0 : th->x, bx = x1 < th->x + th->w - 1 ? x1 : th->x + th->w - 1;
        if (ax > bx) continue;
        const int cx = th->x + th->w / 2, cy = th->y + th->h / 2;
        const float g = r.glowing ? (float)(r.lamp_wx[cx] * r.lamp_wy[cy]) / 65025.0f : 0.0f;
        const uint16_t *pixels = th->pixels + (size_t)(y - th->y) * (size_t)th->w - th->x;
        const uint8_t *alpha = th->alpha + (size_t)(y - th->y) * (size_t)th->w - th->x;
        for (int px = ax; px <= bx; ++px) {
            const int a = alpha[px];
            if (!a) continue;
            int c[3], under[3];
            rgb_of(pixels[px], c);
            rgb_of(out[px - x0], under);
            for (int k = 0; k < 3; ++k) {
                const int lit = (int)((float)c[k] * t->thing[k] + g * t->glow[k]);
                c[k] = under[k] + (lit - under[k]) * a / 255;
            }
            out[px - x0] = rgb565(c[0], c[1], c[2]);
        }
    }
}

uint32_t chr_room_paint(const chr_target_t *t, unsigned painter)
{
    if (!r.ready || !t) return 0;
    const int64_t began = xiaotai_time_us();
    const int x0 = t->x0 < 0 ? 0 : t->x0, x1 = t->x1 >= (int)r.width ? r.width - 1 : t->x1;
    const int y0 = t->y0 < 0 ? 0 : t->y0, y1 = t->y1 >= (int)r.height ? r.height - 1 : t->y1;
    if (x0 > x1 || y0 > y1) return 0;
    const int n = x1 - x0 + 1;
    const bool kept = r.kept && x0 >= r.kept_x0 && x1 <= r.kept_x1;
    const tables_t *tb = r.now;
    uint32_t read_us = 0, reads = 0;
    for (int y = y0; y <= y1; ++y) {
        const uint8_t *idx;
        if (kept) idx = r.kept + (size_t)y * (size_t)(r.kept_x1 - r.kept_x0 + 1) + (size_t)(x0 - r.kept_x0);
        else {
            const int64_t asked = xiaotai_time_us();
            idx = r.read(r.ctx, painter, r.pixels_at + (uint32_t)y * r.width + (uint32_t)x0, (size_t)n);
            read_us += (uint32_t)(xiaotai_time_us() - asked);
            ++reads;
        }
        uint16_t *out = (uint16_t *)(void *)(t->pixels + (size_t)(y - t->y0) * t->stride) + (x0 - t->x0);
        if (!idx) {
            for (int i = 0; i < n; ++i) out[i] = r.lut[0][0];
            continue;
        }
        const uint32_t gy = r.glowing ? (uint32_t)r.lamp_wy[y] * (LEVELS - 1U) : 0U;
        if (!gy) {
            const uint16_t *lut = r.lut[0];
            for (int i = 0; i < n; ++i) out[i] = lut[idx[i]];
        } else {
            const uint16_t *d = dither[y & 3];
            const uint8_t *gx = r.lamp_wx + x0;
            for (int i = 0; i < n; ++i) out[i] = r.lut[(gx[i] * gy + d[(x0 + i) & 3]) >> 16][idx[i]];
        }
        /* The bulbs, as far along as the string is lit. */
        if (y >= r.bulbs_y && y < r.bulbs_y + r.bulbs_h) {
            const int bx0 = x0 > r.bulbs_x ? x0 : r.bulbs_x;
            int bx1 = x1 < r.bulbs_x + r.bulbs_w - 1 ? x1 : r.bulbs_x + r.bulbs_w - 1;
            if (bx1 >= (int)tb->upto) bx1 = (int)tb->upto - 1;
            const uint8_t *weights = r.bulbs + (size_t)(y - r.bulbs_y) * r.bulbs_w - r.bulbs_x;
            static const int none[3] = {0, 0, 0};
            for (int x = bx0; x <= bx1; ++x)
                if (weights[x]) out[x - x0] = lit_pixel(tb, idx[x - x0], x, y, weights[x], 0, none);
        }
        /* The morning outside the window. */
        if (tb->sky > 0.0f && y < r.window_y1 && x0 < r.window_x1 && r.window_wy[y]) {
            static const float dawn_top[3] = {0.72f, 0.84f, 0.96f}, dawn_low[3] = {1.0f, 0.88f, 0.74f};
            const float q = minf(1.0f, (float)y / 470.0f);
            int sky[3];
            for (int k = 0; k < 3; ++k) sky[k] = (int)lroundf(tb->sky * 255.0f * (dawn_top[k] * (1.0f - q) + dawn_low[k] * q));
            const int wx1 = x1 < r.window_x1 - 1 ? x1 : r.window_x1 - 1;
            for (int x = x0; x <= wx1; ++x) {
                const int window = r.window_wx[x] * r.window_wy[y] / 255;
                if (window) out[x - x0] = lit_pixel(tb, idx[x - x0], x, y, 0, window, sky);
            }
        }
        /* The world outside, and the things of the day. */
        const outside_t *ox = r.x;
        if (ox) {
            if (y >= ox->y && y < ox->y + ox->h) {
                const int ax = x0 > ox->x ? x0 : ox->x, bx = x1 < ox->x + ox->w - 1 ? x1 : ox->x + ox->w - 1;
                if (ax <= bx) outside_row(tb, y, ax, bx, x0, idx, out);
            }
            things_row(tb, y, x0, x1, out);
        }
        if (t->swap)
            for (int i = 0; i < n; ++i) out[i] = (uint16_t)(out[i] >> 8 | out[i] << 8);
    }
    const uint32_t spent = (uint32_t)(xiaotai_time_us() - began), pixels = (uint32_t)n * (uint32_t)(y1 - y0 + 1);
    count_add(&r.paints, 1U);
    count_add(&r.pixels, pixels);
    count_add(&r.paint_us, spent);
    count_add(&r.read_us, read_us);
    count_add(&r.reads, reads);
    if (spent > atomic_load_explicit(&r.paint_max_us, memory_order_relaxed))
        atomic_store_explicit(&r.paint_max_us, spent, memory_order_relaxed);
    return pixels;
}

void chr_room_info(chr_room_info_t *out, bool reset)
{
    if (!out) return;
    const size_t tables = 2U * ((size_t)r.width + r.height) + (size_t)r.bulbs_w * r.bulbs_h;
    *out = (chr_room_info_t){
        .paints = atomic_load(&r.paints), .pixels = atomic_load(&r.pixels), .paint_us = atomic_load(&r.paint_us),
        .paint_max_us = atomic_load(&r.paint_max_us), .read_us = atomic_load(&r.read_us), .reads = atomic_load(&r.reads),
        .steps = r.steps_taken, .step_us = r.step_us,
        .kept_bytes = r.kept ? (uint32_t)(r.kept_x1 - r.kept_x0 + 1) * r.height : 0U,
        .resident_bytes = r.ready ? (uint32_t)(tables + 3U * sizeof(tables_t) + LEVELS * sizeof(*r.lut)) + (r.x ? r.x->bytes : 0U) : 0U,
        .flakes = atomic_load(&r.flake_rects)};
    if (reset) {
        atomic_store(&r.paints, 0U);
        atomic_store(&r.pixels, 0U);
        atomic_store(&r.paint_us, 0U);
        atomic_store(&r.paint_max_us, 0U);
        atomic_store(&r.read_us, 0U);
        atomic_store(&r.reads, 0U);
        atomic_store(&r.flake_rects, 0U);
    }
}

/* ----------------------------------------------------------------- the days */

/* Days since 1970-01-01 as a date (H. Hinnant's civil_from_days). */
static void civil(int32_t days, int *year, int *month, int *day)
{
    const int32_t z = days + 719468, era = (z >= 0 ? z : z - 146096) / 146097;
    const uint32_t doe = (uint32_t)(z - era * 146097);
    const uint32_t yoe = (doe - doe / 1460U + doe / 36524U - doe / 146096U) / 365U;
    const uint32_t doy = doe - (365U * yoe + yoe / 4U - yoe / 100U), mp = (5U * doy + 2U) / 153U;
    *day = (int)(doy - (153U * mp + 2U) / 5U + 1U);
    *month = (int)(mp < 10U ? mp + 3U : mp - 9U);
    *year = (int)yoe + era * 400 + (*month <= 2);
}

int32_t chr_day_of(int year, int month, int date)
{
    year -= month <= 2;
    const int32_t era = (year >= 0 ? year : year - 399) / 400;
    const uint32_t yoe = (uint32_t)(year - era * 400);
    const uint32_t doy = (153U * (uint32_t)(month > 2 ? month - 3 : month + 9) + 2U) / 5U + (uint32_t)date - 1U;
    const uint32_t doe = yoe * 365U + yoe / 4U - yoe / 100U + doy;
    return era * 146097 + (int32_t)doe - 719468;
}

const char *chr_holiday(int32_t day)
{
    if (day < 0) return NULL;
    const char *holiday = xiaotai_theme_lcd_holiday(day);
    if (holiday) return holiday;
    int year = 0, month = 0, date = 0;
    civil(day, &year, &month, &date);
    return month == 12 && date == 24 ? "平安夜" : month == 12 && date == 25 ? "圣诞节" : NULL;
}

static bool named(int32_t day, const char *name)
{
    const char *holiday = day >= 0 ? xiaotai_theme_lcd_holiday(day) : NULL;
    return holiday && !strcmp(holiday, name);
}

void chr_room_calendar(int32_t day, chr_room_days_t *out)
{
    *out = (chr_room_days_t){.season = CHR_SPRING, .moon = -1};
    if (day < 0) return;
    int year = 0, month = 0, date = 0;
    civil(day, &year, &month, &date);
    out->season = month >= 3 && month <= 5 ? CHR_SPRING : month >= 6 && month <= 8 ? CHR_SUMMER
                  : month >= 9 && month <= 11 ? CHR_AUTUMN : CHR_WINTER;
    /* The moon's age: days since a new moon (2000-01-06 18:14 UTC, day 10962.76), in synodic months. */
    double age = fmod((double)day + 0.5 - 10962.76, 29.530589);
    if (age < 0.0) age += 29.530589;
    out->moon = (int8_t)((int)(age + 0.5) % 30);
    out->big_moon = named(day, "中秋节");
    if (out->big_moon) out->moon = 15;
    out->snow = out->season == CHR_WINTER;
    out->tree = month == 12 && date >= 20 && date <= 26;
    /* The 福: from the day before 除夕 to 元宵节, the 15th day of the year. */
    for (int32_t after = -2; after <= 14 && !out->fu; ++after) out->fu = named(day - after, "春节");
}

void chr_room_days(const chr_room_days_t *days)
{
    if (!days) return;
    const chr_room_days_t *was = &r.days;
    if (days->season == was->season && days->moon == was->moon && days->big_moon == was->big_moon &&
        days->snow == was->snow && days->fu == was->fu && days->tree == was->tree)
        return;
    r.days = *days;
    if (!r.ready || !r.x) return;
    apply();
    r.dirty = true;
}

chr_room_days_t chr_room_days_now(void) { return r.days; }
bool chr_room_has_outside(void) { return r.ready && r.x; }
bool chr_room_snowing(void) { return r.ready && r.x && r.x->snowing; }

bool chr_room_moon(int16_t *x, int16_t *y)
{
    if (!r.ready || !r.x || r.days.moon < MOON_FIRST || r.days.moon > MOON_LAST || r.now->outdoor[1] < 0.5f) return false;
    if (x) *x = r.x->moon_x;
    if (y) *y = r.x->moon_y;
    return true;
}

static chr_rect_t flake_rect(const flake_t *f)
{
    const int x0 = (int)floorf(f->x - f->size - 1.0f), y0 = (int)floorf(f->y - f->size - 1.0f);
    const int x1 = (int)ceilf(f->x + f->size + 1.0f), y1 = (int)ceilf(f->y + f->size + 1.0f);
    return (chr_rect_t){(int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0 + 1), (int16_t)(y1 - y0 + 1)};
}

static chr_rect_t joined(chr_rect_t a, chr_rect_t b)
{
    const int x0 = a.x < b.x ? a.x : b.x, y0 = a.y < b.y ? a.y : b.y;
    const int x1 = a.x + a.width > b.x + b.width ? a.x + a.width : b.x + b.width;
    const int y1 = a.y + a.height > b.y + b.height ? a.y + a.height : b.y + b.height;
    return (chr_rect_t){(int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0)};
}

static bool meet(chr_rect_t a, chr_rect_t b)
{
    return a.x <= b.x + b.width && b.x <= a.x + a.width && a.y <= b.y + b.height && b.y <= a.y + a.height;
}

size_t chr_room_snow(uint32_t dt_ms, chr_rect_t *rects, size_t max)
{
    outside_t *x = r.x;
    if (!r.ready || !x) return 0;
    if (!r.days.snow || r.now->outdoor[1] < 0.5f || !rects || !max) {
        x->snowing = false;
        return 0;
    }
    const bool was = x->snowing;
    x->snow_ms += dt_ms;
    if (was && x->snow_ms < SNOW_MS) return 0;
    const float dt = was ? minf(0.5f, (float)x->snow_ms / 1000.0f) : 0.0f;
    x->snow_ms = 0;
    x->snowing = true;
    const chr_rect_t inside = {x->x, x->y, x->w, x->h};
    size_t n = 0;
    for (unsigned i = 0; i < FLAKES; ++i) {
        flake_t *f = &x->flakes[i];
        const chr_rect_t before = flake_rect(f);
        f->y += f->fall * dt;
        f->phase += 1.8f * dt;
        if (f->y - f->size - 1.0f > (float)(x->y + x->h)) flake_anew(x, f, (float)x->y - f->size);
        f->x = f->base + f->sway * sinf(f->phase);
        chr_rect_t rect = was ? joined(before, flake_rect(f)) : flake_rect(f);
        if (!meet(rect, inside)) continue;
        /* Within the outside. */
        const int x0 = rect.x > x->x ? rect.x : x->x, y0 = rect.y > x->y ? rect.y : x->y;
        const int x1 = rect.x + rect.width < x->x + x->w ? rect.x + rect.width : x->x + x->w;
        const int y1 = rect.y + rect.height < x->y + x->h ? rect.y + rect.height : x->y + x->h;
        if (x1 <= x0 || y1 <= y0) continue;
        rect = (chr_rect_t){(int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0)};
        size_t into = n;
        for (size_t j = 0; j < n; ++j)
            if (meet(rects[j], rect)) into = j;
        if (into == n && n == max) into = n - 1;
        if (into < n) rects[into] = joined(rects[into], rect);
        else rects[n++] = rect;
    }
    atomic_fetch_add_explicit(&r.flake_rects, (unsigned)n, memory_order_relaxed);
    return n;
}
