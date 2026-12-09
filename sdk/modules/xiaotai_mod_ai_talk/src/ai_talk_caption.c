// SPDX-License-Identifier: MIT
#include "ai_talk_internal.h"

#include <inttypes.h>
#include <stddef.h>
#include <string.h>
#include "xiaotai/port/log.h"
#include "xiaotai/port/mem.h"
#include "xiaotai/port/os.h"

#define ORDER_SLOTS 8U
/* Sentences of an answer kept at once. Each caption comes as its sentence is about to be heard (when it
 * came less its begin_time_ms stayed within 40 ms over the answers of 2026-11-24, stories of 14
 * sentences among them), so one is heard and the next is on its way; an answer of more loses its
 * oldest, which have been heard. */
#define SENTENCE_SLOTS 4U
/* Most bytes of a sentence on the console; a longer one is cut at a character and marked. */
#define LOG_SENTENCE_BYTES 160U
/* The answer's first sound is looked for from a second before its first caption came (the two come
 * together, give or take the playout's delay); one not heard 1.5 s after it never will be (the
 * speaker is muted, or plays none of it). */
#define VOICE_BEFORE_MS 1000U
#define VOICE_WAIT_MS 1500U
/* A sentence is shown this long before it is heard: what drawing it takes. */
#define SHOW_AHEAD_MS 120
/* A sentence's own first sound is looked for from this long before it is due until this long after;
 * none there: it ran on from the one before without a pause. One found no later than SHIFT after it
 * was due moves the answer's clock there: the playout dropped or stretched some of the voice before it
 * (a board with a small downlink drops about 0.2 s as an answer begins, its downlink full), which
 * begin_time_ms does not know. */
#define SENTENCE_EARLY_MS 300U
#define SENTENCE_LATE_MS 1000
#define SENTENCE_SHIFT_MS 300
/* How long the voice takes when the service does not say: 169 to 197 ms a character, marks
 * included, over a story of 2026-12-05 (from each sentence's begin_time_ms); a Latin letter less. */
enum { SAY_CHARACTER_MS = 180, SAY_DIGIT_MS = 150, SAY_LETTER_MS = 70, SAY_MARK_MS = 30 };

typedef struct {
    int32_t group;
    uint32_t sequence;
    xiaotai_ai_talk_speaker_t speaker; /* NONE marks a free slot */
} order_entry_t;

/* One sentence of the answer: its bytes in the text, where the service says it begins and ends in
 * the answer's voice (-1: it did not), and when its first caption came. */
typedef struct {
    uint16_t from, size;
    int32_t begin_ms, end_ms;
    uint32_t came_ms;
} sentence_t;

/* One allocation: the order table, and the sentences only with XIAOTAI_AI_TALK_SENTENCES. */
typedef struct {
    order_entry_t order[ORDER_SLOTS];
    sentence_t sentence[SENTENCE_SLOTS];
} tables_t;
#define TABLES_BYTES (XIAOTAI_AI_TALK_SENTENCES ? sizeof(tables_t) : offsetof(tables_t, sentence))

enum { VOICE_AWAITED = 0, VOICE_HEARD, VOICE_UNHEARD };

static struct {
    xiaotai_ai_talk_caption_t value;
    tables_t *tables;
    unsigned next_order;
    int32_t group;
    size_t sentence_from;   /* where the AI's sentence being said began in value.text */
    /* The answer: its sentences kept (the oldest first) and how many went before them, the one shown
     * last, when its first caption came and when its first sound is heard. */
    unsigned kept;
    uint32_t dropped, shown;
    uint32_t came_ms, voice_ms;
    uint8_t voice;
    int32_t hushed;         /* an answer cut short: its group, whose late captions are not shown; -1: none */
} s_caption;
/* For AT+AI: the last emotion word as it came, and how many captions brought one since boot. */
static char s_word[XIAOTAI_AI_TALK_EMOTION_MAX];
static uint32_t s_words;

static uint32_t now_ms(void) { return (uint32_t)(xiaotai_time_us() / 1000); }

void ai_talk_caption_reset(void)
{
    xiaotai_mem_free(s_caption.value.text);
    xiaotai_mem_free(s_caption.tables);
    memset(&s_caption, 0, sizeof(s_caption));
    s_caption.hushed = -1;
}

void ai_talk_caption_start(size_t bytes)
{
    if (!bytes || s_caption.value.text) return;
    s_caption.value.text = xiaotai_mem_calloc(XIAOTAI_MEM_BULK, bytes, 1);
    if (s_caption.value.text) s_caption.tables = xiaotai_mem_calloc(XIAOTAI_MEM_BULK, 1, TABLES_BYTES);
    if (!s_caption.value.text || !s_caption.tables) {
        XIAOTAI_LOGW("ai_talk", "caption storage unavailable");
        ai_talk_caption_reset();
        return;
    }
    s_caption.value.capacity = bytes;
}

void ai_talk_caption_begin(uint32_t session)
{
    char *text = s_caption.value.text;
    const size_t capacity = s_caption.value.capacity;
    s_caption.value = (xiaotai_ai_talk_caption_t){.session = session, .text = text, .capacity = capacity};
    if (text) text[0] = '\0';
    if (s_caption.tables) memset(s_caption.tables, 0, TABLES_BYTES);
    s_caption.group = s_caption.hushed = -1;
    s_caption.next_order = 0;
    s_caption.sentence_from = 0;
    s_caption.kept = 0;
}

/* The first `cut` bytes of the text go, and with them the oldest sentence kept (all of them when the
 * cut is the whole text). */
static void drop_front(size_t cut)
{
    xiaotai_ai_talk_caption_t *value = &s_caption.value;
    if (cut > value->size) cut = value->size;
    const unsigned gone = !s_caption.kept ? 0U : cut == value->size ? s_caption.kept : 1U;
    memmove(value->text, value->text + cut, value->size - cut + 1U);
    value->size -= cut;
    s_caption.sentence_from = s_caption.sentence_from > cut ? s_caption.sentence_from - cut : 0U;
    if (s_caption.kept) {
        sentence_t *kept = s_caption.tables->sentence;
        memmove(kept, kept + gone, (s_caption.kept - gone) * sizeof(*kept));
        s_caption.kept -= gone;
        s_caption.dropped += gone;
        for (unsigned i = 0; i < s_caption.kept; ++i) kept[i].from = (uint16_t)(kept[i].from - cut);
    }
    value->truncated = false;
}

/* Before a new sentence of the answer: room for `more` bytes and for one more sentence, made by
 * letting the oldest go. For bytes, not the one shown last nor any after it: the next sentence comes
 * while the one before is still being heard, and that one stays until its time is up. A new one that
 * then does not fit is cut where the room ends (the default room holds two of the longest sentences).
 * Sentences not kept (XIAOTAI_AI_TALK_SENTENCES off): what came before goes when the new one does not fit. */
static void make_room(size_t more)
{
    xiaotai_ai_talk_caption_t *value = &s_caption.value;
    while (value->size) {
        const bool heard = s_caption.kept && s_caption.shown && s_caption.dropped + 1U >= s_caption.shown;
        if (s_caption.kept < SENTENCE_SLOTS && (value->size + more < value->capacity || heard)) break;
        drop_front(s_caption.kept > 1U ? s_caption.tables->sentence[1].from : value->size);
    }
}

/* The AI's caption, accepted: the sentence it began or went on with. */
static void note_sentence(bool begins, size_t offset, bool done, int32_t begin_ms, int32_t end_ms)
{
    if (!XIAOTAI_AI_TALK_SENTENCES) return;
    const xiaotai_ai_talk_caption_t *value = &s_caption.value;
    sentence_t *kept = s_caption.tables->sentence;
    if (begins) {
        if (value->size <= offset || s_caption.kept >= SENTENCE_SLOTS) return;
        kept[s_caption.kept++] = (sentence_t){.from = (uint16_t)offset, .begin_ms = -1, .end_ms = -1,
                                              .came_ms = now_ms()};
    }
    if (!s_caption.kept) return;
    sentence_t *last = &kept[s_caption.kept - 1U];
    last->size = (uint16_t)(value->size - last->from);
    if (done) {
        last->begin_ms = begin_ms;
        last->end_ms = end_ms;
    }
}

bool ai_talk_caption_hush(void)
{
    xiaotai_ai_talk_caption_t *value = &s_caption.value;
    if (!value->text || value->speaker != XIAOTAI_AI_TALK_SPEAKER_AI) return false;
    s_caption.hushed = s_caption.group;
    s_caption.kept = 0;
    s_caption.sentence_from = 0;
    if (!value->size) return false;
    /* Nobody's words: not even the answer's label stays. */
    value->speaker = XIAOTAI_AI_TALK_SPEAKER_NONE;
    value->size = 0;
    value->text[0] = '\0';
    value->truncated = false;
    ++value->revision;
    return true;
}

uint32_t ai_talk_caption_revision(void) { return s_caption.value.revision; }

const char *ai_talk_caption_word(uint32_t *count)
{
    *count = s_words;
    return s_word;
}

static bool accept_sequence(xiaotai_ai_talk_speaker_t speaker, int32_t group, uint32_t sequence)
{
    order_entry_t *order = s_caption.tables->order;
    for (unsigned i = 0; i < ORDER_SLOTS; ++i) {
        order_entry_t *entry = &order[i];
        if (entry->speaker == speaker && entry->group == group) {
            if (sequence <= entry->sequence) return false;
            entry->sequence = sequence;
            return true;
        }
    }
    order[s_caption.next_order] = (order_entry_t){.speaker = speaker, .group = group, .sequence = sequence};
    s_caption.next_order = (s_caption.next_order + 1U) % ORDER_SLOTS;
    return true;
}

/* Raw Unicode comes from the JSON string as-is. Reject incomplete and invalid
 * units before accepting the caption or changing its sequence. */
static size_t utf8_bytes(const char *text, size_t size)
{
    if (!size) return 0;
    const uint8_t first = (uint8_t)text[0];
    if (first < 0x80U) return 1;
    if (first < 0xc2U || first > 0xf4U) return 0;
    const size_t n = first < 0xe0U ? 2U : first < 0xf0U ? 3U : 4U;
    if (size < n) return 0;
    const uint8_t second = (uint8_t)text[1];
    if ((first == 0xe0U && second < 0xa0U) || (first == 0xedU && second >= 0xa0U) ||
        (first == 0xf0U && second < 0x90U) || (first == 0xf4U && second >= 0x90U)) return 0;
    for (size_t i = 1; i < n; ++i) {
        if (((uint8_t)text[i] & 0xc0U) != 0x80U) return 0;
    }
    return n;
}

static const char *checked_text(const xiaotai_json_view_t *view, size_t *length)
{
    /* Length validation rejects bad escapes and NUL without allocating. */
    if (view->type != XIAOTAI_JSON_STRING || view->length < 2U ||
        xiaotai_json_view_string(view, NULL, 0, NULL) != XIAOTAI_ERR_INVALID_SIZE) return NULL;
    const char *raw = view->text + 1U;
    *length = view->length - 2U; /* The view also includes the quotes. */
    for (size_t i = 0; i < *length;) {
        size_t n = utf8_bytes(raw + i, *length - i);
        if (!n) return NULL;
        i += n;
    }
    return raw;
}

/* Decode one checked unit at a time using the same JSON decoder as other
 * messages. The small token view avoids a second caption-sized buffer. */
static size_t read_unit(const char *text, size_t size, char decoded[5], size_t *written)
{
    if (text[0] != '\\') {
        const size_t n = utf8_bytes(text, size);
        memcpy(decoded, text, n);
        *written = n;
        return n;
    }
    xiaotai_json_token_t token = {.type = XIAOTAI_JSON_STRING, .end = text[1] == 'u' ? 6U : 2U};
    const xiaotai_json_doc_t view = {.text = text, .length = size, .tokens = &token, .count = 1};
    if (xiaotai_json_string(&view, 0, decoded, 5, written) == XIAOTAI_OK) return token.end;
    token.end = 12U; /* complete, already validated surrogate pair */
    return xiaotai_json_string(&view, 0, decoded, 5, written) == XIAOTAI_OK ? token.end : 0U;
}

static size_t store_text(const char *raw, size_t length, char *out, size_t capacity, size_t previous,
                         bool *changed, bool *truncated)
{
    size_t size = 0;
    for (size_t i = 0; i < length;) {
        char unit[5];
        size_t n = 0;
        const size_t consumed = read_unit(raw + i, length - i, unit, &n);
        if (!consumed || n > capacity - size - 1U) {
            *truncated = true;
            break;
        }
        if (size + n > previous || memcmp(out + size, unit, n) != 0) *changed = true;
        memcpy(out + size, unit, n);
        size += n;
        i += consumed;
    }
    if (size != previous) *changed = true;
    out[size] = '\0';
    return size;
}

/* A finished sentence, once, on the console (docs/日志规范.md): what the user said, or one sentence of the
 * answer with its emotion word. Printed from the caption itself, cut at a character: nothing allocated. */
static void log_sentence(uint32_t session, xiaotai_ai_talk_speaker_t who, const char *text, size_t size,
                         const char *emotion, int32_t begin_ms)
{
    size_t n = size < LOG_SENTENCE_BYTES ? size : LOG_SENTENCE_BYTES;
    while (n && n < size && ((unsigned char)text[n] & 0xC0U) == 0x80U) --n;
    const char *more = n < size ? "..." : "";
    if (who == XIAOTAI_AI_TALK_SPEAKER_AI) {
        /* b=: where it begins in its answer's voice, as the service said. */
        XIAOTAI_LOGI("ai_talk", "said gen=%" PRIu32 " b=%" PRId32 "%s%s: %.*s%s", session, begin_ms,
                     emotion[0] ? " emotion=" : "", emotion, (int)n, text, more);
    } else {
        XIAOTAI_LOGI("ai_talk", "heard gen=%" PRIu32 ": %.*s%s", session, (int)n, text, more);
    }
}

bool ai_talk_caption_apply(const xiaotai_json_view_t *params, xiaotai_ai_talk_speaker_t *speaker,
                           bool *final)
{
    xiaotai_ai_talk_caption_t *value = &s_caption.value;
    if (!value->text || !value->session) return false;
    enum {TYPE, SEQUENCE, UTTERANCE, TEXT, FINAL, MODE, EMOTION, BEGIN, END, FIELDS};
    static const char *const names[FIELDS] = {
        [TYPE] = "caption_type", [SEQUENCE] = "seq_num", [UTTERANCE] = "utterance_id", [TEXT] = "text",
        [FINAL] = "is_final", [MODE] = "mode", [EMOTION] = "emotion", [BEGIN] = "begin_time_ms",
        [END] = "end_time_ms",
    };
    xiaotai_json_view_t fields[FIELDS];
    ai_talk_fields(params, names, fields, FIELDS);
    double type, number;
    if (!ai_talk_number(&fields[TYPE], &type)) return false;
    const bool has_sequence = fields[SEQUENCE].type != 0;
    uint32_t sequence = 0;
    if (has_sequence) {
        if (!ai_talk_number(&fields[SEQUENCE], &number) || !(number >= 0.0 && number <= UINT32_MAX) ||
            number != (uint32_t)number) return false;
        sequence = (uint32_t)number;
    }
    int32_t group = -1;
    if (ai_talk_number(&fields[UTTERANCE], &number) &&
        number >= 0.0 && number <= INT32_MAX && number == (int32_t)number) group = (int32_t)number;
    size_t raw_size = 0;
    const char *raw = checked_text(&fields[TEXT], &raw_size);
    if (!raw) return false;
    const xiaotai_ai_talk_speaker_t who = type == 1.0 ? XIAOTAI_AI_TALK_SPEAKER_AI : XIAOTAI_AI_TALK_SPEAKER_USER;
    /* What is left of an answer cut short is not shown. */
    const bool ai = who == XIAOTAI_AI_TALK_SPEAKER_AI;
    if (ai && group >= 0 && group == s_caption.hushed) return false;
    /* The service numbers the pieces of a sentence from 1; 0 is a caption it did not number, and
     * says nothing of order: every caption came that way on 2026-11-26. */
    if (group >= 0 && has_sequence && sequence && !accept_sequence(who, group, sequence)) return false;
    bool done = false;
    (void)xiaotai_json_view_bool(&fields[FINAL], &done);
    const bool new_turn = who != value->speaker || group != s_caption.group;
    const bool pieces = ai_talk_number(&fields[MODE], &number) && number == 1.0;
    /* An answer goes on with the pieces of a sentence, and with a whole sentence after a finished one:
     * the service sends an answer sentence by sentence under one utterance. Whole text over a
     * sentence that is not finished corrects it. */
    const bool append = ai && !new_turn && (pieces || value->final);
    /* A new sentence of the answer, when it begins: the oldest kept go if there is no room for it. */
    const bool begins = ai && (!append || value->final);
    if (!append) {
        s_caption.sentence_from = 0;
        s_caption.kept = 0;
        if (new_turn) {
            s_caption.dropped = s_caption.shown = 0;
            s_caption.came_ms = now_ms();
            s_caption.voice = VOICE_AWAITED;
            s_caption.hushed = -1;
        }
    } else if (begins) {
        make_room(raw_size);
    }
    const size_t offset = append ? value->size : 0;
    /* Nothing is pasted after a lost unit; a new sentence after a cut one is whole of its own. */
    bool truncated = append && value->truncated && !begins;
    bool changed = new_turn || done != value->final, repeated = false;
    if (!truncated) {
        value->size = offset + store_text(raw, raw_size, value->text + offset, value->capacity - offset,
                                          value->size - offset, &changed, &truncated);
        /* The same finished sentence again is not said twice. */
        const size_t added = value->size - offset;
        if (append && !pieces && added && added <= offset &&
            !memcmp(value->text + offset - added, value->text + offset, added)) {
            value->size = offset;
            value->text[offset] = '\0';
            truncated = value->truncated;
            changed = done != value->final;
            repeated = true;
        }
    }
    char emotion[XIAOTAI_AI_TALK_EMOTION_MAX] = {0};
    if (who == XIAOTAI_AI_TALK_SPEAKER_AI) {
        size_t emotion_size = 0;
        const xiaotai_json_view_t *tag = &fields[EMOTION];
        const bool valid = checked_text(tag, &emotion_size) &&
                           xiaotai_json_view_string(tag, emotion, sizeof(emotion), NULL) == XIAOTAI_OK && emotion[0];
        if (valid) {
            ++s_words;
            memcpy(s_word, emotion, sizeof(s_word));
        } else if (value->speaker == XIAOTAI_AI_TALK_SPEAKER_AI) {
            /* Only the last caption of a sentence brings the word. The answer goes on in the mood of
             * the sentence before it until then; what the user says ends it. */
            memcpy(emotion, value->emotion, sizeof(emotion));
        } else emotion[0] = '\0';
    }
    if (truncated != value->truncated || strcmp(emotion, value->emotion) != 0) changed = true;
    /* A finished sentence of the AI: a new one, and when it will be heard in its answer if the service says. */
    int32_t end_ms = -1;
    if (ai && done && !repeated) {
        ++value->sentences;
        value->begin_ms = ai_talk_number(&fields[BEGIN], &number) && number >= 0.0 && number <= 600000.0 ?
                          (int32_t)number : -1;
        if (ai_talk_number(&fields[END], &number) && number >= 0.0 && number <= 600000.0) end_ms = (int32_t)number;
        changed = true;
    }
    if (ai && !repeated) note_sentence(begins, offset, done, value->begin_ms, end_ms);
    if (new_turn) ++value->paragraph;
    if (changed) ++value->revision;
    value->speaker = who;
    value->final = done;
    value->truncated = truncated;
    memcpy(value->emotion, emotion, sizeof(emotion));
    s_caption.group = group;
    if (done && !repeated && (who == XIAOTAI_AI_TALK_SPEAKER_AI || changed)) {
        const size_t from = who == XIAOTAI_AI_TALK_SPEAKER_AI && s_caption.sentence_from <= value->size ?
                            s_caption.sentence_from : 0U;
        log_sentence(value->session, who, value->text + from, value->size - from, value->emotion, value->begin_ms);
        if (who == XIAOTAI_AI_TALK_SPEAKER_AI) s_caption.sentence_from = value->size;
    }
    *speaker = who;
    *final = done;
    return true;
}

/* How long the voice takes to say these words, for a sentence the service gave no time to. */
static uint32_t say_ms(const char *text, size_t size)
{
    uint32_t ms = 0;
    for (size_t i = 0; i < size; ++i) {
        const unsigned char c = (unsigned char)text[i];
        if (c >= 0xC0U) ms += SAY_CHARACTER_MS;
        else if (c < 0x80U && c != ' ' && c != '\n')
            ms += c >= '0' && c <= '9' ? SAY_DIGIT_MS : ((c | 0x20U) >= 'a' && (c | 0x20U) <= 'z') ? SAY_LETTER_MS :
                  SAY_MARK_MS;
    }
    return ms;
}

/* The answer's first sound, once: heard, or given up for. */
static void listen(uint32_t now)
{
    if (s_caption.voice != VOICE_AWAITED) return;
    uint32_t at = 0;
    if (xiaotai_media_voice_began(s_caption.came_ms - VOICE_BEFORE_MS, &at)) {
        s_caption.voice = VOICE_HEARD;
        s_caption.voice_ms = at;
        /* How long after its caption came the answer is heard (negative: before). */
        XIAOTAI_LOGI("ai_talk", "voice gen=%" PRIu32 " %+" PRId32, s_caption.value.session,
                     (int32_t)(at - s_caption.came_ms));
    } else if (now - s_caption.came_ms >= VOICE_WAIT_MS) {
        s_caption.voice = VOICE_UNHEARD;
        s_caption.voice_ms = s_caption.came_ms;
        XIAOTAI_LOGI("ai_talk", "voice gen=%" PRIu32 " none", s_caption.value.session);
    }
}

bool xiaotai_ai_talk_voice(xiaotai_ai_talk_voice_t *out)
{
    const xiaotai_ai_talk_caption_t *value = &s_caption.value;
    if (!XIAOTAI_AI_TALK_SENTENCES || !out || !value->text || !value->session ||
        value->speaker != XIAOTAI_AI_TALK_SPEAKER_AI || !s_caption.kept)
        return false;
    const uint32_t now = now_ms();
    listen(now);
    const sentence_t *kept = s_caption.tables->sentence;
    int32_t due[SENTENCE_SLOTS];
    for (unsigned i = 0; i < s_caption.kept; ++i) {
        /* Where it begins: as the service said; the answer's first, at its first sound; another, as
         * long after the first as its caption came after the first's (they come at the voice's pace). */
        const uint32_t n = s_caption.dropped + i;
        int32_t begin = kept[i].begin_ms >= 0 ? kept[i].begin_ms : n ? (int32_t)(kept[i].came_ms - s_caption.came_ms) : 0;
        if (i && begin < due[i - 1U]) begin = due[i - 1U];
        due[i] = begin;
    }
    uint32_t base = 0;
    int32_t elapsed = 0;
    unsigned at = 0;
    for (bool again = true; again;) {
        again = false;
        /* Until the first sound is heard, the answer is taken to begin when its first caption came. */
        base = s_caption.voice == VOICE_AWAITED ? s_caption.came_ms : s_caption.voice_ms;
        elapsed = (int32_t)(now - base);
        at = 0;
        for (unsigned i = 1; i < s_caption.kept; ++i)
            if (elapsed >= due[i] - SHOW_AHEAD_MS) at = i;
        /* Never back to one shown before. */
        while (at + 1U < s_caption.kept && s_caption.dropped + at + 1U < s_caption.shown) ++at;
        if (s_caption.dropped + at + 1U <= s_caption.shown) break;
        /* On to the next: when the one before was heard to begin, against when it was taken to (the
         * first sound after the pause before it, the pause as long as voice_began's at least); the
         * clock goes there, and where it is now is looked at again. */
        s_caption.shown = s_caption.dropped + at + 1U;
        if (!at || s_caption.voice != VOICE_HEARD) break;
        const uint32_t taken = base + (uint32_t)due[at - 1U], next = base + (uint32_t)due[at];
        uint32_t began = 0;
        if (xiaotai_media_voice_began(taken - SENTENCE_EARLY_MS, &began) &&
            (int32_t)(began - taken) < SENTENCE_LATE_MS && (int32_t)(began - next) < 0) {
            const int32_t off = (int32_t)(began - taken);
            XIAOTAI_LOGI("ai_talk", "voiced gen=%" PRIu32 " n=%" PRIu32 " %+" PRId32, value->session,
                         s_caption.dropped + at, off);
            if (off && off <= SENTENCE_SHIFT_MS) {
                s_caption.voice_ms += (uint32_t)off;
                again = true;
            }
        } else {
            XIAOTAI_LOGI("ai_talk", "voiced gen=%" PRIu32 " n=%" PRIu32 " none", value->session, s_caption.dropped + at);
        }
    }
    const sentence_t *e = &kept[at];
    uint32_t span;
    if (at + 1U < s_caption.kept) span = (uint32_t)(due[at + 1U] - due[at]);
    else if (e->end_ms > due[at]) span = (uint32_t)(e->end_ms - due[at]);
    else span = say_ms(value->text + e->from, e->size);
    *out = (xiaotai_ai_talk_voice_t){
        .session = value->session, .paragraph = value->paragraph, .sentence = s_caption.dropped + at + 1U,
        .from = e->from, .size = e->size, .heard_ms = elapsed - due[at], .span_ms = span ? span : 1U,
        .next_ms = at + 1U < s_caption.kept ? (elapsed < due[at + 1U] - SHOW_AHEAD_MS ?
                                                due[at + 1U] - SHOW_AHEAD_MS - elapsed : 0) : -1,
        .heard = s_caption.voice == VOICE_HEARD, .settled = s_caption.voice != VOICE_AWAITED,
    };
    return true;
}

bool xiaotai_ai_talk_caption_read(xiaotai_ai_talk_caption_t *caption)
{
    const xiaotai_ai_talk_caption_t *value = &s_caption.value;
    if (!caption || (!caption->text && caption->capacity) ||
        (caption->revision == value->revision && caption->session == value->session)) return false;
    char *out = caption->text;
    const size_t capacity = caption->capacity;
    *caption = *value;
    caption->text = out;
    caption->capacity = capacity;
    caption->size = 0;
    if (capacity) {
        while (caption->size < value->size) {
            const size_t n = utf8_bytes(value->text + caption->size, value->size - caption->size);
            if (!n || n > capacity - caption->size - 1U) break;
            caption->size += n;
        }
        if (caption->size) memcpy(out, value->text, caption->size);
        out[caption->size] = '\0';
        if (caption->size != value->size) caption->truncated = true;
    }
    return true;
}
