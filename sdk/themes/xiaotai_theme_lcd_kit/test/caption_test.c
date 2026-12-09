// SPDX-License-Identifier: MIT
/* theme_lcd_caption: a caption longer than its box is read from its
 * beginning a page at a time (xiaotai/theme_lcd_caption.h), and a character
 * the 26 px face lacks is drawn as large from the 18 px face. */
#include "lvgl.h"
#include "xiaotai/theme_lcd_caption.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

LV_FONT_DECLARE(lcd_font_cn_26);
LV_FONT_DECLARE(lcd_font_cn_26_scaled);
LV_FONT_DECLARE(ui_font_cn_18);

/* The C6 AMOLED's conversation caption: two lines of the 26 px face. */
enum { WIDTH = 332, SPACE = 4, BOX = 2 * 30 + SPACE };

static const char *line_of(const char *text, unsigned line, size_t *size)
{
    for (; line; ++text) {
        if (*text == '\n') --line;
        assert(*text);
    }
    const char *end = strchr(text, '\n');
    *size = end ? (size_t)(end - text) : strlen(text);
    return text;
}

static bool ends_with(const char *text, size_t size, const char *tail)
{
    const size_t n = strlen(tail);
    return size >= n && !memcmp(text + size - n, tail, n);
}

static bool has_ink(lv_font_glyph_dsc_t *glyph)
{
    lv_draw_buf_t *buf = lv_draw_buf_create(glyph->box_w, glyph->box_h, LV_COLOR_FORMAT_A8, LV_STRIDE_AUTO);
    const lv_draw_buf_t *bitmap = buf ? lv_font_get_glyph_bitmap(glyph, buf) : NULL;
    unsigned inked = 0;
    for (unsigned y = 0; bitmap && y < glyph->box_h; ++y) {
        for (unsigned x = 0; x < glyph->box_w; ++x) inked += bitmap->data[y * bitmap->header.stride + x] > 128;
    }
    if (buf) lv_draw_buf_destroy(buf);
    return inked > glyph->box_w;   /* strokes, not a speck */
}

static void pages(lv_obj_t *label)
{
    xiaotai_theme_lcd_caption_t c = {0};
    /* The greeting of 2026-12-08, three lines: it begins with who speaks, and
     * its first page ends at a pause, not inside a word. */
    const char *greeting = "AI：嗨，我是小钛。想聊聊天，听故事，放音乐还是帮你联系家人？";
    xiaotai_theme_lcd_caption_set(&c, label, greeting, WIDTH, BOX, XIAOTAI_THEME_LCD_CAPTION_MIDDLE, 0);
    const char *text = lv_label_get_text(label);
    printf("greeting: %s\n", text);
    assert(c.rows == 2 && c.lines == 3 && c.page == 0 && c.fresh);
    size_t size;
    const char *line = line_of(text, 0, &size);
    assert(!strncmp(line, "AI：嗨", strlen("AI：嗨")));
    line = line_of(text, 1, &size);
    assert(ends_with(line, size, "，") || ends_with(line, size, "。"));
    line = line_of(text, 2, &size);
    assert(ends_with(line, size, "家人？"));
    assert(lv_obj_get_style_y(label, LV_PART_MAIN) == 0);

    /* The first tick starts its time; the page stays as long as it takes to say. */
    const uint32_t stay = xiaotai_theme_lcd_caption_tick(&c, label, 1000);
    assert(stay >= 1500 && stay < 6000 && c.page == 0 && !c.fresh);
    assert(xiaotai_theme_lcd_caption_tick(&c, label, 1000 + stay - 1) == 1 && c.page == 0);
    /* Then the last page, one line at the top of the box (in its middle, the
     * line before would show above it); nothing is pending. */
    assert(xiaotai_theme_lcd_caption_tick(&c, label, 1000 + stay) == 0 && c.page == 1);
    assert(lv_obj_get_style_y(label, LV_PART_MAIN) == -2 * (30 + SPACE));
    assert(xiaotai_theme_lcd_caption_tick(&c, label, 60000) == 0 && c.page == 1);

    /* The next sentence of the answer: the page stays, and the words go on. */
    char grown[512];
    snprintf(grown, sizeof(grown), "%s%s", greeting, "我可以给你讲一个小刺猬的故事，它住在森林深处。");
    xiaotai_theme_lcd_caption_set(&c, label, grown, WIDTH, BOX, XIAOTAI_THEME_LCD_CAPTION_MIDDLE, 0);
    assert(c.page == 1 && !c.fresh && c.lines > 4);
    assert(lv_obj_get_style_y(label, LV_PART_MAIN) == -2 * (30 + SPACE));
    /* Its time was up already, but words came onto it: it stays as long as
     * they take to say (some 13 characters), then turns to the next page. */
    const uint32_t more = xiaotai_theme_lcd_caption_tick(&c, label, 60001);
    printf("grown page stays %u ms more\n", (unsigned)more);
    assert(c.page == 1 && more >= 1500 && more <= 3000);
    assert(xiaotai_theme_lcd_caption_tick(&c, label, 60001 + more - 1) == 1 && c.page == 1);
    (void)xiaotai_theme_lcd_caption_tick(&c, label, 60001 + more);
    assert(c.page == 2 && c.shown_ms == 60001 + more);

    /* Nothing, then words: a new caption, its first page's time from its first tick. */
    xiaotai_theme_lcd_caption_set(&c, label, "", WIDTH, BOX, XIAOTAI_THEME_LCD_CAPTION_MIDDLE, 0);
    (void)xiaotai_theme_lcd_caption_tick(&c, label, 61000);
    xiaotai_theme_lcd_caption_set(&c, label, greeting, WIDTH, BOX, XIAOTAI_THEME_LCD_CAPTION_MIDDLE, 0);
    assert(c.page == 0 && c.fresh);
    assert(xiaotai_theme_lcd_caption_tick(&c, label, 65000) >= 1500 && c.page == 0);
    /* Words that land on a later page only: the page shown keeps its own time. */
    char later[512];
    snprintf(later, sizeof(later), "%s%s", greeting, "好的。");
    xiaotai_theme_lcd_caption_set(&c, label, later, WIDTH, BOX, XIAOTAI_THEME_LCD_CAPTION_MIDDLE, 0);
    assert(c.page == 0 && !c.fresh && c.more_ms == 0);

    /* The other speaker: from the beginning again, in the middle of the box. */
    xiaotai_theme_lcd_caption_set(&c, label, "你：讲个故事吧", WIDTH, BOX, XIAOTAI_THEME_LCD_CAPTION_MIDDLE, 0);
    assert(c.page == 0 && c.fresh && c.lines == 1);
    assert(!strcmp(lv_label_get_text(label), "你：讲个故事吧"));
    assert(lv_obj_get_style_y(label, LV_PART_MAIN) == (BOX - 30) / 2);
    assert(xiaotai_theme_lcd_caption_tick(&c, label, 70000) == 0);
    /* The same words again (an emotion came): nothing moves. */
    xiaotai_theme_lcd_caption_set(&c, label, "你：讲个故事吧", WIDTH, BOX, XIAOTAI_THEME_LCD_CAPTION_MIDDLE, 0);
    assert(c.page == 0 && !c.fresh);

    /* A corrected sentence before the page shown starts over. */
    xiaotai_theme_lcd_caption_set(&c, label, grown, WIDTH, BOX, XIAOTAI_THEME_LCD_CAPTION_MIDDLE, 0);
    (void)xiaotai_theme_lcd_caption_tick(&c, label, 80000);
    assert(xiaotai_theme_lcd_caption_tick(&c, label, 90000) > 0 && c.page == 1);
    char corrected[512];
    snprintf(corrected, sizeof(corrected), "AI：嘿，%s", grown + strlen("AI：嗨，"));
    xiaotai_theme_lcd_caption_set(&c, label, corrected, WIDTH, BOX, XIAOTAI_THEME_LCD_CAPTION_MIDDLE, 0);
    assert(c.page == 0 && c.fresh);

    /* Top-aligned (a hint, not a conversation): a short page stands at the top. */
    xiaotai_theme_lcd_caption_set(&c, label, "轻触唤醒对话", WIDTH, BOX, XIAOTAI_THEME_LCD_CAPTION_TOP, 0);
    assert(lv_obj_get_style_y(label, LV_PART_MAIN) == 0);

    /* No line begins with a closing mark, whatever LVGL would have done. */
    xiaotai_theme_lcd_caption_set(&c, label, "好的，已经帮你把 Wi-Fi 音箱的音量调到 60%，另外提醒一下：明天早上 "
                                  "7:30 的闹钟还开着，需要我顺便把 XiaoTai 的勿扰模式也打开吗？", WIDTH, BOX,
                                  XIAOTAI_THEME_LCD_CAPTION_MIDDLE, 0);
    text = lv_label_get_text(label);
    printf("mixed: %s\n", text);
    for (unsigned i = 1; i < c.lines; ++i) {
        line = line_of(text, i, &size);
        assert(strncmp(line, "，", 3) && strncmp(line, "。", 3) && strncmp(line, "？", 3) && strncmp(line, "：", 3));
    }
    assert(strstr(text, "7:30") && strstr(text, "Wi-Fi") && strstr(text, "60%"));
    /* Nor does one end inside a number the mark after it would have split. */
    for (unsigned i = 0; i + 1 < c.lines; ++i) {
        line = line_of(text, i, &size);
        const char last = line[size - 1], first = line[size + 1];
        assert(!(last >= '0' && last <= '9' && first >= '0' && first <= '9'));
    }
}

/* The voice's own time for the caption (the view's duration_ms): shared out among the pages by their
 * words, the speaker's label taking none, and no page shorter than it takes to see that it came. */
static void voiced(lv_obj_t *label)
{
    xiaotai_theme_lcd_caption_t c = {0};
    const char *greeting = "AI：嗨，我是小钛。想聊聊天，听故事，放音乐还是帮你联系家人？";
    xiaotai_theme_lcd_caption_set(&c, label, greeting, WIDTH, BOX, XIAOTAI_THEME_LCD_CAPTION_BOTTOM, 4500);
    assert(c.pace && c.lines == 3 && c.page == 0);
    const uint32_t first = xiaotai_theme_lcd_caption_tick(&c, label, 1000);
    assert(xiaotai_theme_lcd_caption_tick(&c, label, 1000 + first) == 0 && c.page == 1);
    printf("voiced: %u + %u ms of 4500\n", (unsigned)first, (unsigned)c.stay_ms);
    assert(first + c.stay_ms >= 4450 && first + c.stay_ms <= 4500);

    /* Slower than the estimate: the same pages, each up longer. */
    xiaotai_theme_lcd_caption_set(&c, label, "", WIDTH, BOX, XIAOTAI_THEME_LCD_CAPTION_BOTTOM, 0);
    xiaotai_theme_lcd_caption_set(&c, label, greeting, WIDTH, BOX, XIAOTAI_THEME_LCD_CAPTION_BOTTOM, 9000);
    const uint32_t slow = xiaotai_theme_lcd_caption_tick(&c, label, 2000);
    assert(slow >= 2 * first && slow <= 2 * first + 20);

    /* Said in a moment: every page stays 600 ms. */
    xiaotai_theme_lcd_caption_set(&c, label, "", WIDTH, BOX, XIAOTAI_THEME_LCD_CAPTION_BOTTOM, 0);
    xiaotai_theme_lcd_caption_set(&c, label, greeting, WIDTH, BOX, XIAOTAI_THEME_LCD_CAPTION_BOTTOM, 200);
    assert(xiaotai_theme_lcd_caption_tick(&c, label, 5000) == 600);

    /* One that fits stands on the bottom of the box. */
    xiaotai_theme_lcd_caption_set(&c, label, "AI：好的。", WIDTH, BOX, XIAOTAI_THEME_LCD_CAPTION_BOTTOM, 900);
    assert(c.lines == 1 && lv_obj_get_style_y(label, LV_PART_MAIN) == BOX - 30);
    assert(xiaotai_theme_lcd_caption_tick(&c, label, 6000) == 0);
}

static void face(void)
{
    /* What the answers say is in the 26 px face itself. */
    for (const char *p = "嗨喔欸嗯猬橘喽咪羁惬偎遛晖噗馨—·①α"; *p;) {
        uint32_t letter = 0;
        const unsigned char lead = (unsigned char)*p;
        const int n = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
        letter = n == 1 ? lead : lead & (0x3Fu >> (n - 1));
        for (int i = 1; i < n; ++i) letter = letter << 6 | ((unsigned char)p[i] & 0x3Fu);
        p += n;
        lv_font_glyph_dsc_t g;
        assert(lv_font_get_glyph_dsc(&lcd_font_cn_26, &g, letter, 0) && g.resolved_font == &lcd_font_cn_26);
    }
    /* One it lacks (冇, GBK only) is the 18 px face's, as tall as the 26 px glyphs and on their line. */
    lv_font_glyph_dsc_t small, large, own;
    assert(lv_font_get_glyph_dsc(&ui_font_cn_18, &small, 0x5187, 0) && small.resolved_font == &ui_font_cn_18);
    assert(lv_font_get_glyph_dsc(&lcd_font_cn_26, &large, 0x5187, 0) && large.resolved_font == &lcd_font_cn_26_scaled);
    assert(lv_font_get_glyph_dsc(&lcd_font_cn_26, &own, 0x6728, 0) && own.resolved_font == &lcd_font_cn_26);   /* 木 */
    printf("U+5187: 18 px %ux%u adv %u -> %ux%u adv %u at %d,%d; 木 %ux%u adv %u at %d,%d\n", small.box_w,
           small.box_h, small.adv_w, large.box_w, large.box_h, large.adv_w, large.ofs_x, large.ofs_y, own.box_w,
           own.box_h, own.adv_w, own.ofs_x, own.ofs_y);
    assert(large.adv_w >= own.adv_w - 1 && large.adv_w <= own.adv_w + 1);
    assert(large.box_h + 2 >= own.box_h && large.box_h <= own.box_h + 3);
    assert(large.ofs_y >= own.ofs_y - 2 && large.ofs_y <= own.ofs_y + 2);
    assert(has_ink(&large));
    assert(lcd_font_cn_26_scaled.line_height == lcd_font_cn_26.line_height &&
           lcd_font_cn_26_scaled.base_line == lcd_font_cn_26.base_line);
    /* Nothing for what neither face has. */
    assert(!lcd_font_cn_26_scaled.get_glyph_dsc(&lcd_font_cn_26_scaled, &large, 0x1F600, 0));
}

int main(void)
{
    lv_init();
    lv_display_t *display = lv_display_create(368, 448);
    assert(display);
    lv_obj_t *box = lv_obj_create(lv_display_get_screen_active(display));
    lv_obj_set_size(box, WIDTH, BOX);
    lv_obj_set_style_pad_all(box, 0, 0);
    lv_obj_set_style_border_width(box, 0, 0);
    lv_obj_t *label = lv_label_create(box);
    lv_obj_set_style_text_font(label, &lcd_font_cn_26, 0);
    lv_obj_set_style_text_line_space(label, SPACE, 0);
    lv_obj_set_width(label, lv_pct(100));
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    pages(label);
    voiced(label);
    face();
    lv_deinit();
    printf("caption: pages and the scaled face pass\n");
    return 0;
}
