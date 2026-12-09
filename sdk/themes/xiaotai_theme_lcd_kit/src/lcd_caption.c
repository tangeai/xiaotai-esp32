// SPDX-License-Identifier: MIT
#include "xiaotai/theme_lcd_caption.h"

#include <string.h>
#include "lcd_internal.h"
#include "xiaotai/port/mem.h"

/* How long the assistant's voice takes: 169 to 197 ms a character, marks
 * included, over the sentences of a story it told on 2026-12-05 (from the
 * begin_time_ms of each). A Latin letter takes less, a digit about as much. */
enum { SAY_CHARACTER_MS = 180, SAY_DIGIT_MS = 150, SAY_LETTER_MS = 70, SAY_MARK_MS = 30, PAGE_LEAST_MS = 1500 };
/* A page timed by the voice stays this long at least: long enough to see that it came. */
enum { VOICE_PAGE_LEAST_MS = 600 };

typedef struct {
    const lv_font_t *font;
    int32_t width;
    uint32_t rows;
} layout_t;

static uint32_t hash(const char *text, size_t size)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < size; ++i) h = (h ^ (uint8_t)text[i]) * 16777619u;
    return h;
}

/* The caption with a break after every line but the last, into `out` (NULL:
 * only measured); the last line of a page that more follows ends at its last
 * pause, if that leaves a third of it. Returns the bytes; *lines: how many. */
static size_t lay_out(const layout_t *m, const char *text, char *out, uint32_t *lines)
{
    size_t used = 0;
    uint32_t count = 0;
    const char *at = text;
    for (const char *cut; (cut = lcd_prose_line(at, m->font, m->width, NULL)) != NULL; at = cut) {
        if (++count % m->rows == 0 && *cut && cut[-1] != '\n') {
            const char *pause = lcd_prose_pause(at, cut, m->font, m->width / 3);
            if (pause) cut = pause;
        }
        if (out) memcpy(out + used, at, (size_t)(cut - at));
        used += (size_t)(cut - at);
        if (*cut && cut[-1] != '\n') {
            if (out) out[used] = '\n';
            ++used;
        }
    }
    const size_t rest = strlen(at);   /* what LVGL could not break */
    if (rest) {
        if (out) memcpy(out + used, at, rest);
        used += rest;
        ++count;
    }
    if (out) out[used] = '\0';
    *lines = count;
    return used;
}

static const char *line_at(const char *text, uint32_t line)
{
    for (; line && *text; ++text) {
        if (*text == '\n') --line;
    }
    return text;
}

/* How long the words from `from` to `end` take to say. */
static uint32_t say(const char *from, const char *end)
{
    uint32_t ms = 0;
    for (const char *p = from; p < end && *p; ++p) {
        const unsigned char c = (unsigned char)*p;
        if (c >= 0xC0) {
            ms += SAY_CHARACTER_MS;   /* the first byte of a character beyond ASCII */
        } else if (c < 0x80 && c != ' ' && c != '\n') {
            ms += c >= '0' && c <= '9' ? SAY_DIGIT_MS : ((c | 0x20) >= 'a' && (c | 0x20) <= 'z') ? SAY_LETTER_MS :
                  SAY_MARK_MS;
        }
    }
    return ms;
}

/* After a speaker's label ("AI：", "你："), which is not said. */
static const char *spoken(const char *text)
{
    const char *p = text;
    for (int n = 0; n < 4 && *p && *p != '\n'; ++n) {
        if (!strncmp(p, "\xEF\xBC\x9A", 3)) return p[3] ? p + 3 : text;
        p += ((unsigned char)*p >= 0xF0) ? 4 : ((unsigned char)*p >= 0xE0) ? 3 : ((unsigned char)*p >= 0xC0) ? 2 : 1;
    }
    return text;
}

/* The words' time as the voice says them: the estimate, or the voice's own when the caption came with it. */
static uint32_t voiced(const xiaotai_theme_lcd_caption_t *c, uint32_t ms)
{
    return c->pace ? (uint32_t)(((uint64_t)ms * c->pace) >> 8) : ms;
}

/* How long the page that begins at `from` stays (the first page: from the beginning of the caption). */
static uint32_t say_ms(const xiaotai_theme_lcd_caption_t *c, const char *from, uint32_t rows)
{
    const uint32_t ms = voiced(c, say(c->page ? from : spoken(from), line_at(from, rows)));
    const uint32_t least = c->pace ? VOICE_PAGE_LEAST_MS : PAGE_LEAST_MS;
    return ms < least ? least : ms;
}

static int32_t pitch_of(lv_obj_t *label, int32_t *space)
{
    *space = lv_obj_get_style_text_line_space(label, LV_PART_MAIN);
    return lv_font_get_line_height(lv_obj_get_style_text_font(label, LV_PART_MAIN)) + *space;
}

static void place(const xiaotai_theme_lcd_caption_t *c, lv_obj_t *label)
{
    int32_t space;
    const int32_t pitch = pitch_of(label, &space);
    const uint32_t first = c->page * c->rows;
    const uint32_t shown = c->lines - first < c->rows ? c->lines - first : c->rows;
    const int32_t height = (int32_t)shown * pitch - space;
    /* Only the first page may stand in the middle: below a later one's top, the
     * lines before it would show. */
    const int32_t room = c->page == 0 && height < c->box ? c->box - height : 0;
    const int32_t top = c->align == XIAOTAI_THEME_LCD_CAPTION_MIDDLE ? room / 2 :
                        c->align == XIAOTAI_THEME_LCD_CAPTION_BOTTOM ? room : 0;
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, top - (int32_t)first * pitch);
}

void xiaotai_theme_lcd_caption_set(xiaotai_theme_lcd_caption_t *c, void *obj, const char *text, int32_t width,
                                   int32_t box, xiaotai_theme_lcd_caption_align_t align, uint32_t voice_ms)
{
    lv_obj_t *label = obj;
    if (!c || !label) return;
    if (!text) text = "";
    int32_t space;
    const int32_t pitch = pitch_of(label, &space);
    const int32_t rows = pitch > 0 ? (box + space) / pitch : 1;
    const layout_t m = {.font = lv_obj_get_style_text_font(label, LV_PART_MAIN), .width = width,
                        .rows = rows > 1 ? (uint32_t)rows : 1U};
    c->rows = m.rows;
    c->box = box;
    c->align = (uint8_t)align;
    uint32_t lines = 0;
    char *out = width > 0 ? xiaotai_mem_alloc(XIAOTAI_MEM_BULK, lay_out(&m, text, NULL, &lines) + 1U) : NULL;
    if (!out) {
        /* No room for the breaks: the words as they came, from their beginning. */
        lcd_text(label, text);
        *c = (xiaotai_theme_lcd_caption_t){.rows = m.rows, .box = box, .align = (uint8_t)align};
        lv_obj_align(label, LV_ALIGN_TOP_MID, 0, 0);
        return;
    }
    (void)lay_out(&m, text, out, &lines);
    /* The voice's time over the estimate's, for every page of this caption. */
    const uint32_t estimate = say(spoken(text), text + strlen(text));
    c->pace = voice_ms && estimate ? (uint32_t)(((uint64_t)voice_ms << 8) / estimate) : 0U;
    if (voice_ms && estimate && !c->pace) c->pace = 1U;
    /* The page shown as it was, to see what the new words add to it. */
    const char *was = line_at(lv_label_get_text(label), c->page * m.rows), *was_end = line_at(was, m.rows);
    /* The same caption, grown or corrected after the page shown, stays there.
     * The first words after none are a new caption. */
    const size_t size = strlen(text);
    const bool grown = c->said && size >= c->said && hash(text, c->said) == c->said_key;
    const uint32_t pages = (lines + m.rows - 1U) / m.rows;
    const uint32_t at = (uint32_t)(line_at(out, c->page * m.rows) - out);
    const bool same_before = c->page > 0 && at == c->from && hash(out, at) == c->key;
    if (!(c->page < pages && (grown || same_before))) {
        c->page = 0;
        c->fresh = true;
        c->more_ms = 0;
    } else if (!c->fresh) {
        /* Words that came onto the page shown are read before it turns. */
        const char *is = out + at, *is_end = line_at(is, m.rows);
        size_t same = 0;
        while (is + same < is_end && was + same < was_end && is[same] == was[same]) ++same;
        const uint32_t more = voiced(c, say(is + same, is_end));
        if (more > c->more_ms) c->more_ms = more;
    }
    c->from = (uint32_t)(line_at(out, c->page * m.rows) - out);
    c->key = hash(out, c->from);
    c->said = (uint32_t)size;
    c->said_key = hash(text, size);
    lcd_text(label, out);
    xiaotai_mem_free(out);
    c->lines = lines;
    c->stay_ms = say_ms(c, line_at(lv_label_get_text(label), c->page * m.rows), m.rows);
    place(c, label);
}

uint32_t xiaotai_theme_lcd_caption_tick(xiaotai_theme_lcd_caption_t *c, void *obj, uint32_t now_ms)
{
    lv_obj_t *label = obj;
    if (!c || !label || !c->rows) return 0;
    if (c->fresh) {
        c->fresh = false;
        c->shown_ms = now_ms;
        c->more_ms = 0;
    } else if (c->more_ms) {
        /* At least the new words' time left, counted from now. */
        const uint32_t more = c->more_ms < c->stay_ms ? c->more_ms : c->stay_ms;
        if (now_ms - c->shown_ms > c->stay_ms - more) c->shown_ms = now_ms - (c->stay_ms - more);
        c->more_ms = 0;
    }
    const uint32_t pages = (c->lines + c->rows - 1U) / c->rows;
    if (c->page + 1U >= pages) return 0;
    const uint32_t spent = now_ms - c->shown_ms;
    if (spent < c->stay_ms) return c->stay_ms - spent;
    const char *text = lv_label_get_text(label);
    const char *from = line_at(text, ++c->page * c->rows);
    c->from = (uint32_t)(from - text);
    c->key = hash(text, c->from);
    c->stay_ms = say_ms(c, from, c->rows);
    c->shown_ms = now_ms;
    place(c, label);
    return c->page + 1U < pages ? c->stay_ms : 0;
}
