// SPDX-License-Identifier: MIT
/* The last resort of the 26 px text face (lcd_font_cn_26, whose fallback this
 * is): a character it does not carry is taken from the complete 18 px face
 * (some 21 000 characters with its supplement) and drawn 13/9 as large, on the
 * 26 px line and base line. A rare character then stands as tall as its
 * neighbours, a little softer, instead of a size smaller and higher up in the
 * line. Nothing is kept: the glyph is enlarged into the buffer LVGL draws it
 * from, each time it is drawn. */
#include "lvgl.h"

LV_FONT_DECLARE(ui_font_cn_18);
LV_FONT_DECLARE(ui_font_cn_18_supplement);

/* 26 px over 18 px, and the 26 px face's line (scripts/generate_lcd_theme_assets.py). */
enum { UP = 13, DOWN = 9, LINE = 30, BASE = 6 };
/* Which of the two 18 px faces a glyph index is of. */
#define FROM_SUPPLEMENT 0x80000000u

static int32_t up(int32_t v)
{
    return (v * UP + (v >= 0 ? DOWN / 2 : -(DOWN / 2))) / DOWN;
}

static bool glyph_dsc(const lv_font_t *font, lv_font_glyph_dsc_t *out, uint32_t letter, uint32_t next)
{
    (void)font;
    (void)next;
    lv_font_glyph_dsc_t g;
    if (!lv_font_get_glyph_dsc(&ui_font_cn_18, &g, letter, 0) || g.is_placeholder || !g.resolved_font ||
        g.resolved_font->get_glyph_bitmap != lv_font_get_bitmap_fmt_txt) return false;
    *out = g;
    out->resolved_font = NULL;
    out->gid.index = g.gid.index | (g.resolved_font == &ui_font_cn_18_supplement ? FROM_SUPPLEMENT : 0U);
    out->adv_w = (uint16_t)up(g.adv_w);
    if (g.box_w && g.box_h) {
        /* The box's edges, enlarged: the glyph stays where it was on its base line. */
        out->ofs_x = (int16_t)up(g.ofs_x);
        out->ofs_y = (int16_t)up(g.ofs_y);
        out->box_w = (uint16_t)(up(g.ofs_x + g.box_w) - out->ofs_x);
        out->box_h = (uint16_t)(up(g.ofs_y + g.box_h) - out->ofs_y);
    }
    out->format = LV_FONT_GLYPH_FORMAT_A8;
    out->stride = 0;
    return true;
}

/* Read between pixels, a stroke's edges come out wide and grey and the glyph
 * looks fainter than its neighbours. This takes them back: the faint fringe
 * goes, a stroke's middle is fully inked, what was half inked stays half. */
enum { FRINGE = 48, CORE = 176 };

static uint8_t firm(uint32_t v)
{
    return v <= FRINGE ? 0U : v >= CORE ? 255U : (uint8_t)((v - FRINGE) * 255U / (CORE - FRINGE));
}

/* One pixel of a plain bitmap, 0..255; outside its box, none. */
static uint32_t ink(const uint8_t *bits, uint32_t bpp, int32_t w, int32_t h, int32_t x, int32_t y)
{
    if (x < 0 || y < 0 || x >= w || y >= h) return 0;
    const uint32_t bit = (uint32_t)(y * w + x) * bpp, mask = (1U << bpp) - 1U;
    return ((bits[bit >> 3] >> (8U - bpp - (bit & 7U))) & mask) * 255U / mask;
}

static const void *glyph_bitmap(lv_font_glyph_dsc_t *g, lv_draw_buf_t *buf)
{
    const lv_font_t *face = (g->gid.index & FROM_SUPPLEMENT) ? &ui_font_cn_18_supplement : &ui_font_cn_18;
    const lv_font_fmt_txt_dsc_t *d = face->dsc;
    const uint32_t id = g->gid.index & ~FROM_SUPPLEMENT;
    if (!buf || g->req_raw_bitmap || !id || d->bitmap_format != LV_FONT_FMT_TXT_PLAIN || d->stride ||
        !(d->bpp == 1 || d->bpp == 2 || d->bpp == 4 || d->bpp == 8)) return NULL;
    const lv_font_fmt_txt_glyph_dsc_t *s = &d->glyph_dsc[id];
    const uint8_t *bits = &d->glyph_bitmap[s->bitmap_index];
    const int32_t w = s->box_w, h = s->box_h;
    /* Each pixel's middle, back in the 18 px glyph's box, in 256ths, read between its four neighbours. Top down:
     * the 26 px box's top is ofs_y + box_h above the base line, the 18 px one's s->ofs_y + h. */
    const int32_t top = g->ofs_y + g->box_h, source_top = s->ofs_y + h;
    uint8_t *row = buf->data;
    for (int32_t y = 0; y < g->box_h; ++y, row += buf->header.stride) {
        const int32_t sy = (source_top * 256 - ((top * 256 - (2 * y + 1) * 128) * DOWN) / UP) - 128;
        const int32_t y0 = sy >> 8, fy = sy & 255;
        for (int32_t x = 0; x < g->box_w; ++x) {
            const int32_t sx = (((g->ofs_x * 256 + (2 * x + 1) * 128) * DOWN) / UP) - s->ofs_x * 256 - 128;
            const int32_t x0 = sx >> 8, fx = sx & 255;
            const uint32_t above = ink(bits, d->bpp, w, h, x0, y0) * (uint32_t)(256 - fx) +
                                   ink(bits, d->bpp, w, h, x0 + 1, y0) * (uint32_t)fx;
            const uint32_t below = ink(bits, d->bpp, w, h, x0, y0 + 1) * (uint32_t)(256 - fx) +
                                   ink(bits, d->bpp, w, h, x0 + 1, y0 + 1) * (uint32_t)fx;
            row[x] = firm((above * (uint32_t)(256 - fy) + below * (uint32_t)fy + 32768U) >> 16);
        }
    }
    lv_draw_buf_flush_cache(buf, NULL);
    return buf;
}

const lv_font_t lcd_font_cn_26_scaled = {
    .get_glyph_dsc = glyph_dsc,
    .get_glyph_bitmap = glyph_bitmap,
    .line_height = LINE, .base_line = BASE, .subpx = LV_FONT_SUBPX_NONE,
};
