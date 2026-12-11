// SPDX-License-Identifier: MIT
/* What the device tells the character. Events arrive on the owner task; the
 * character lives on the UI task. Between them sits a mailbox of plain atomic
 * words: the conditions that hold, the reaction that waits to play (and the
 * greeting), and what the test bench asked to see.
 *
 * Events are subscribed by name. The units that emit them (network, platform,
 * calls, an alarm, settings, gestures) are not dependencies of the character:
 * a product without one of them never emits its events, and the character
 * simply never reacts to them. tests/sdk/integration/character_events_test.c holds
 * the names against the headers that publish them. */
#include "chr_director.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "chr_room.h"
#include "chr_scene.h"
#include "xiaotai/at_command.h"
#include "xiaotai/framework.h"
#include "xiaotai/port/kv.h"
#include "xiaotai/port/os.h"

static atomic_uint conditions, cues, cue_ms, shown, shown_until;
static atomic_bool alone;      /* the bench asked for painting on one core */
static atomic_int volume;
static int last_volume = -1;
static bool been_online;       /* since the start: the first time is part of the greeting */
static bool talking;           /* from where an AI talk is connected on, to its last word */
/* Her room's events. Bound and online (both, for the first meeting); the day she met you (days since 1970, local), as
 * stored, MET_UNKNOWN until it has been read; when the wake word was last heard (device ms, 0: never). */
enum { MET_NEVER = -1, MET_UNKNOWN = -2 };
static atomic_bool bound, online;
static atomic_int met_day;
static atomic_uint wake_word_ms;
#define MET_SPACE "character"
#define MET_KEY "met_day"
/* The last day somebody was with her (days since 1970, local), as stored; MET_UNKNOWN until it has been read. */
static atomic_int seen_day;
#define SEEN_KEY "seen_day"
/* The last day she held up a card (MET_UNKNOWN until read), and whether the first talk since she met you is over (-1
 * until read). A device that met her before the key was kept has talked with her: over. */
static atomic_int card_day, talked;
#define CARD_KEY "card_day"
#define TALKED_KEY "talked"
/* The bench: a scene to play (chr_scene_t, 0 none; SCENE_WAVE: the wave at the end of a talk; SCENE_NEXT: her own time
 * at once), a light to go to (index + 1 | steps << 8, 0 none), and a clock of its own: the minute of the day it showed
 * and when it was set. Minutes of quiet to pretend, and days since somebody was last with her (+ 1, 0 none). */
enum { SCENE_WAVE = 0xFE, SCENE_NEXT = 0xFD, SCENE_PEEK = 0xFC };
static atomic_uint scene_asked, light_asked, fake_minute, fake_set_ms, quiet_asked, seen_asked, met_asked;
static atomic_bool faked, again_asked;
static atomic_int fake_day;     /* the bench's day (DATE) and one; 0: none */
/* The sentences told of and not yet taken: one writer (the owner task), one reader (the UI task). Each is the mood in
 * the top byte and where it begins, plus 3, below. An answer's sentences come a few at a time at most. Those before
 * `sentence_over` are of a talk that is over (the writer moves it; the reader skips to it). */
enum { SENTENCES = 8 };
static atomic_uint sentences[SENTENCES], sentence_in, sentence_out, sentence_over;
static unsigned sentence_next(void)
{
    const unsigned out = atomic_load(&sentence_out), over = atomic_load(&sentence_over);
    return (int)(over - out) > 0 ? over : out;
}

static void hold(uint32_t bits) { atomic_fetch_or(&conditions, bits); }
static void drop(uint32_t bits) { atomic_fetch_and(&conditions, ~bits); }
_Static_assert(CHR_CUE_COUNT <= 32, "the waiting reactions are one bit each of a 32-bit word");
/* One reaction waits for the character, the last, and not for long: what she was not on the screen for is over
 * when she comes back. The greeting alone waits, until the first page she is on. */
enum { CUE_STALE_MS = 5000 };
static uint32_t clock_ms(void) { return (uint32_t)(xiaotai_time_us() / 1000); }
static void play(chr_cue_t cue)
{
    atomic_store(&cue_ms, clock_ms());
    atomic_fetch_and(&cues, 1U << CHR_CUE_GREET);
    atomic_fetch_or(&cues, 1U << cue);
}

/* What the network does in a talk is not shown then, nor afterwards, on whatever page the talk is. */
static void play_network(chr_cue_t cue)
{
    if (!talking) play(cue);
}

void chr_director_handle(const char *name, int32_t value, const char *text)
{
    const uint32_t now = atomic_load(&conditions);
    if (!strcmp(name, "system.started")) play(CHR_CUE_GREET);
    else if (!strcmp(name, "net.down")) {
        if (!(now & CHR_OFFLINE)) play_network(CHR_CUE_SHIVER);
        drop(CHR_CONNECTING);
        hold(CHR_OFFLINE);
    } else if (!strcmp(name, "net.up")) {
        drop(CHR_OFFLINE);
        /* A shiver at the loss that nobody saw is not played at the return. */
        atomic_fetch_and(&cues, ~(1U << CHR_CUE_SHIVER));
        if (xiaotai_module_present("platform")) hold(CHR_CONNECTING);
        else if (now & (CHR_OFFLINE | CHR_CONNECTING)) { drop(CHR_CONNECTING); play_network(CHR_CUE_CHEER); }
    } else if (!strcmp(name, "platform.online")) {
        if (been_online && (now & (CHR_OFFLINE | CHR_CONNECTING))) play_network(CHR_CUE_CHEER);
        been_online = true;
        /* (The platform admits only a bound device: the binding unit takes this as bound too.) */
        atomic_store(&online, true);
        atomic_store(&bound, true);
        drop(CHR_OFFLINE | CHR_CONNECTING);
    } else if (!strcmp(name, "platform.offline")) {
        atomic_store(&online, false);
        if (!(now & CHR_OFFLINE)) hold(CHR_CONNECTING);
    } else if (!strcmp(name, "binding.bound")) atomic_store(&bound, true);
    else if (!strcmp(name, "binding.needed")) atomic_store(&bound, false);
    else if (!strcmp(name, "wake.detected")) {
        const uint32_t at = clock_ms();
        atomic_store(&wake_word_ms, at ? at : 1U);
    } else if (!strcmp(name, "call.incoming")) hold(CHR_RINGING);
    else if (!strcmp(name, "call.connected")) { drop(CHR_RINGING); hold(CHR_IN_CALL); }
    else if (!strcmp(name, "call.ended")) drop(CHR_RINGING | CHR_IN_CALL);
    else if (!strcmp(name, "alarm.ringing")) {
        if (value) hold(CHR_ALARM);
        else { drop(CHR_ALARM); play(CHR_CUE_NOD); }
    } else if (!strcmp(name, "ai_talk.state")) {
        /* A talk is being connected; or it is over for the service, and its last sentence is still being
         * received or played. */
        talking = value != 0;
        if (value == CHR_DIRECTOR_TALK_CONNECTING) hold(CHR_STARTING);
        else drop(CHR_STARTING);
        if (value == CHR_DIRECTOR_TALK_ENDING) hold(CHR_PARTING);
        else drop(CHR_PARTING);
        if (!value) atomic_store(&sentence_over, atomic_load(&sentence_in));     /* what was told of it is over too */
    } else if (!strcmp(name, "companion.sentence")) {
        const unsigned in = atomic_load(&sentence_in);
        if (in - sentence_next() >= SENTENCES) return;   /* nobody takes them: she is not on the screen */
        const int32_t begin = value < CHR_SENTENCE_OWN ? -1 : value > 0xFFFFFC ? 0xFFFFFC : value;
        atomic_store(&sentences[in % SENTENCES], (uint32_t)chr_mood_find(text) << 24 | (uint32_t)(begin - CHR_SENTENCE_OWN));
        atomic_store(&sentence_in, in + 1U);
    } else if (!strcmp(name, "settings.changed")) {
        if (!strcmp(text, "audio.volume")) {
            /* Every setting is announced once at start: only a change is a reaction. */
            if (last_volume >= 0 && last_volume != value) {
                atomic_store(&volume, value);
                play(CHR_CUE_VOLUME);
            }
            last_volume = value;
        } else if (!strcmp(text, "audio.mic_muted")) {
            if (value) hold(CHR_MUTED);
            else drop(CHR_MUTED);
        }
    } else play(CHR_CUE_ERROR);   /* settings.refused, input.rejected, media.output_error */
}

static void on_event(const xiaotai_event_t *event, void *unused)
{
    (void)unused;
    chr_director_handle(event->name, event->args.value, event->args.text);
}

static const char *const events[] = {
    "system.started", "net.down", "net.up", "platform.online", "platform.offline", "call.incoming", "call.connected",
    "call.ended", "alarm.ringing", "ai_talk.state", "settings.changed", "settings.refused", "input.rejected", "media.output_error",
    "companion.sentence", "binding.bound", "binding.needed", "wake.detected",
};

const char *chr_director_event(size_t index)
{
    return index < sizeof(events) / sizeof(events[0]) ? events[index] : NULL;
}

uint32_t chr_director_conditions(void) { return atomic_load_explicit(&conditions, memory_order_relaxed); }

bool chr_director_take_sentence(int32_t *begin_ms, size_t *mood)
{
    const unsigned out = sentence_next();
    if (out == atomic_load(&sentence_in)) {
        atomic_store(&sentence_out, out);
        return false;
    }
    const uint32_t packed = atomic_load(&sentences[out % SENTENCES]);
    atomic_store(&sentence_out, out + 1U);
    *begin_ms = (int32_t)(packed & 0xFFFFFFU) + CHR_SENTENCE_OWN;
    *mood = packed >> 24;
    return true;
}

uint32_t chr_director_take_cues(int32_t *value, uint32_t now_ms)
{
    uint32_t taken = atomic_exchange(&cues, 0U);
    if (value) *value = atomic_load(&volume);
    /* (The step's time was read before it began: an event of the last moment is a little ahead of it.) */
    const int32_t age = (int32_t)(now_ms - atomic_load(&cue_ms));
    const bool stale = age > CUE_STALE_MS || age < -CUE_STALE_MS;
    if (stale || taken & 1U << CHR_CUE_GREET) taken &= 1U << CHR_CUE_GREET;
    return taken;
}

bool chr_director_shown(uint32_t now_ms, uint32_t *packed)
{
    unsigned until = atomic_load_explicit(&shown_until, memory_order_relaxed);
    if (!until) return false;
    if ((int32_t)(until - now_ms) <= 0) {
        /* Over. Left as it is, the difference would turn round in a month. */
        (void)atomic_compare_exchange_strong(&shown_until, &until, 0U);
        return false;
    }
    *packed = atomic_load_explicit(&shown, memory_order_relaxed);
    return true;
}

void chr_director_cue(chr_cue_t cue, int32_t value)
{
    if (cue <= CHR_CUE_NONE || cue >= CHR_CUE_COUNT) return;
    if (cue == CHR_CUE_VOLUME) atomic_store(&volume, value);
    play(cue);
}

void chr_director_set(uint32_t bits, bool on)
{
    if (on) hold(bits);
    else drop(bits);
}

bool chr_director_bound_online(void) { return atomic_load(&bound) && atomic_load(&online); }

int32_t chr_director_met_day(void) { return atomic_load(&met_day); }

void chr_director_set_met(int32_t day)
{
    atomic_store(&met_day, day);
    if (day >= 0) (void)xiaotai_kv_set_int_async(MET_SPACE, MET_KEY, XIAOTAI_KV_I32, day);
    else (void)xiaotai_kv_set_int_async(MET_SPACE, MET_KEY, XIAOTAI_KV_I32, MET_NEVER);
}

int32_t chr_director_seen_day(void) { return atomic_load(&seen_day); }

void chr_director_set_seen(int32_t day)
{
    atomic_store(&seen_day, day);
    (void)xiaotai_kv_set_int_async(MET_SPACE, SEEN_KEY, XIAOTAI_KV_I32, day >= 0 ? day : MET_NEVER);
}

int32_t chr_director_card_day(void) { return atomic_load(&card_day); }

void chr_director_set_card(int32_t day)
{
    atomic_store(&card_day, day);
    (void)xiaotai_kv_set_int_async(MET_SPACE, CARD_KEY, XIAOTAI_KV_I32, day >= 0 ? day : MET_NEVER);
}

int chr_director_talked(void) { return atomic_load(&talked); }

void chr_director_set_talked(bool over)
{
    atomic_store(&talked, over ? 1 : 0);
    (void)xiaotai_kv_set_int_async(MET_SPACE, TALKED_KEY, XIAOTAI_KV_I32, over ? 1 : 0);
}

int chr_director_take_quiet(void) { return (int)atomic_exchange(&quiet_asked, 0U) - 1; }
int chr_director_take_seen_ago(void) { return (int)atomic_exchange(&seen_asked, 0U) - 1; }
int chr_director_take_met_ago(void) { return (int)atomic_exchange(&met_asked, 0U) - 1; }
bool chr_director_take_again(void) { return atomic_exchange(&again_asked, false); }

uint32_t chr_director_wake_word_ms(void) { return atomic_load(&wake_word_ms); }

unsigned chr_director_take_scene(void) { return atomic_exchange(&scene_asked, 0U); }

int chr_director_take_light(unsigned *steps)
{
    const unsigned asked = atomic_exchange(&light_asked, 0U);
    if (!asked) return -1;
    *steps = asked >> 8;
    return (int)(asked & 0xFFU) - 1;
}

bool chr_director_fake_clock(uint32_t now_ms, int *hour, int *minute)
{
    (void)now_ms;
    if (!atomic_load(&faked)) return false;
    /* From the time it was set, on the same clock: a frame's time may be older than a CLOCK given since. */
    const int32_t since = (int32_t)(clock_ms() - atomic_load(&fake_set_ms));
    const uint32_t minutes = atomic_load(&fake_minute) + (since > 0 ? (uint32_t)since / 60000U : 0U);
    *hour = (int)(minutes / 60U % 24U);
    *minute = (int)(minutes % 60U);
    return true;
}

bool chr_director_fake_day(int32_t *day)
{
    const int32_t faked_day = atomic_load(&fake_day);
    if (faked_day <= 0) return false;
    *day = faked_day - 1;
    return true;
}

/* The day she met you, the last day somebody was with her, the last card and the first talk, read once at the start
 * without waiting for storage. */
static void met_read(const xiaotai_kv_value_t *values, size_t count, void *ctx)
{
    (void)ctx;
    const int32_t met = count > 0 && values[0].result == XIAOTAI_OK ? (int32_t)values[0].number : MET_NEVER;
    atomic_store(&met_day, met);
    atomic_store(&seen_day, count > 1 && values[1].result == XIAOTAI_OK ? (int32_t)values[1].number : MET_NEVER);
    atomic_store(&card_day, count > 2 && values[2].result == XIAOTAI_OK ? (int32_t)values[2].number : MET_NEVER);
    /* (Meeting her stores 0; no key and a meeting stored: she was met before the key was kept.) */
    atomic_store(&talked, count > 3 && values[3].result == XIAOTAI_OK ? (values[3].number ? 1 : 0) : met >= 0 ? 1 : 0);
}

/* -------------------------------------------------------------- AT+CHARACTER */

static xiaotai_err_t state_verb(int argc, const char *const *argv, const xiaotai_reply_t *reply)
{
    (void)argc;
    (void)argv;
    chr_scenes_info_t scene;
    chr_scenes_info(&scene);
    xiaotai_at_printf(reply, "+CHARACTER: conditions=%u pending=%u bound=%u online=%u met_day=%d scene=%s",
                      (unsigned)atomic_load(&conditions), (unsigned)atomic_load(&cues), (unsigned)atomic_load(&bound),
                      (unsigned)atomic_load(&online), (int)atomic_load(&met_day),
                      scene.scene < CHR_SCENE_COUNT ? chr_scene_names[scene.scene] : "?");
    return XIAOTAI_OK;
}

/* EVENT <scene|wave|next|peek|unmet>: plays a scene of her day now (chr_scene.h), the wave at the end of a talk, or the
 * next of her own time (when she is free), or her writing with a peek at you soon (chr_scenes_peek()), or forgets that
 * she has met you (the first meeting plays again on the next page she is on). */
static xiaotai_err_t event_verb(int argc, const char *const *argv, const xiaotai_reply_t *reply)
{
    (void)argc;
    (void)reply;
    if (!strcmp(argv[0], "wave")) atomic_store(&scene_asked, SCENE_WAVE);
    else if (!strcmp(argv[0], "next")) atomic_store(&scene_asked, SCENE_NEXT);
    else if (!strcmp(argv[0], "peek")) atomic_store(&scene_asked, SCENE_PEEK);
    else if (!strcmp(argv[0], "unmet")) chr_director_set_met(MET_NEVER);
    else {
        const chr_scene_t scene = chr_scene_find(argv[0]);
        if (scene == CHR_SCENE_NONE) return XIAOTAI_ERR_INVALID_ARG;
        atomic_store(&scene_asked, (unsigned)scene);
    }
    return XIAOTAI_OK;
}

/* CLOCK <hh:mm|off>: her room goes by this time from now on (and on from there), or by the device's clock again. */
static xiaotai_err_t clock_verb(int argc, const char *const *argv, const xiaotai_reply_t *reply)
{
    (void)argc;
    (void)reply;
    if (!strcmp(argv[0], "off")) {
        atomic_store(&faked, false);
        return XIAOTAI_OK;
    }
    unsigned hour = 0, minute = 0;
    char tail = 0;
    if (sscanf(argv[0], "%u:%u%c", &hour, &minute, &tail) != 2 || hour > 23U || minute > 59U) return XIAOTAI_ERR_INVALID_ARG;
    atomic_store(&fake_minute, hour * 60U + minute);
    atomic_store(&fake_set_ms, clock_ms());
    atomic_store(&faked, true);
    return XIAOTAI_OK;
}

/* DATE <yyyy-mm-dd|off>: her room's days go by this date from now on (its season, its moon, its holidays and the days
 * to remember; the time of day stays the clock's), or by the device's clock again. */
static xiaotai_err_t date_verb(int argc, const char *const *argv, const xiaotai_reply_t *reply)
{
    (void)argc;
    (void)reply;
    if (!strcmp(argv[0], "off")) {
        atomic_store(&fake_day, 0);
        return XIAOTAI_OK;
    }
    unsigned year = 0, month = 0, date = 0;
    char tail = 0;
    if (sscanf(argv[0], "%u-%u-%u%c", &year, &month, &date, &tail) != 3 || year < 1971U || year > 2199U || month < 1U ||
        month > 12U || date < 1U || date > 31U)
        return XIAOTAI_ERR_INVALID_ARG;
    atomic_store(&fake_day, chr_day_of((int)year, (int)month, (int)date) + 1);
    return XIAOTAI_OK;
}

/* LIGHT <name> [<steps>]: the room goes to one of its lights (chr_light_names, in either case), in so many steps a
 * second apart. */
static xiaotai_err_t light_verb(int argc, const char *const *argv, const xiaotai_reply_t *reply)
{
    (void)reply;
    uint32_t steps = 1;
    if (argc > 1 && !xiaotai_at_parse_u32(argv[1], 1, 60, &steps)) return XIAOTAI_ERR_INVALID_ARG;
    for (unsigned i = 0; i < CHR_LIGHT_COUNT; ++i) {
        if (strcasecmp(argv[0], chr_light_names[i])) continue;
        atomic_store(&light_asked, (i + 1U) | steps << 8);
        return XIAOTAI_OK;
    }
    return XIAOTAI_ERR_INVALID_ARG;
}

/* ROOM [KEEP <x0> <x1> | FREE]: what drawing the room has cost since the last reading; keep the rows from x0 to x1 in
 * memory instead of reading them from flash as they are drawn, or read them again. */
static xiaotai_err_t room_verb(int argc, const char *const *argv, const xiaotai_reply_t *reply)
{
    if (argc >= 1 && !strcmp(argv[0], "FREE") && argc == 1) chr_room_keep(1, 0);
    else if (argc == 3 && !strcmp(argv[0], "KEEP")) {
        uint32_t x0 = 0, x1 = 0;
        if (!xiaotai_at_parse_u32(argv[1], 0, 2047, &x0) || !xiaotai_at_parse_u32(argv[2], 0, 2047, &x1) || x1 < x0)
            return XIAOTAI_ERR_INVALID_ARG;
        chr_room_keep((int16_t)x0, (int16_t)x1);
    } else if (argc) return XIAOTAI_ERR_INVALID_ARG;
    chr_room_info_t info;
    chr_room_info(&info, true);
    chr_scenes_info_t scene;
    chr_scenes_info(&scene);
    const int light = chr_room_target_named();
    xiaotai_at_printf(reply, "+CHARACTER: room=%u paints=%u pixels=%u paint_ms=%u paint_max_us=%u reads=%u read_ms=%u "
                      "steps=%u step_us=%u kept=%u resident=%u flakes=%u scenes=%u cut=%u waited_ms=%u wait_max_ms=%u light=%s hour=%d night_talk=%u talk=%u sooner_ms=%u",
                      (unsigned)chr_room_ready(), (unsigned)info.paints, (unsigned)info.pixels,
                      (unsigned)(info.paint_us / 1000U), (unsigned)info.paint_max_us, (unsigned)info.reads,
                      (unsigned)(info.read_us / 1000U), (unsigned)info.steps, (unsigned)info.step_us,
                      (unsigned)info.kept_bytes, (unsigned)info.resident_bytes, (unsigned)info.flakes, (unsigned)scene.played,
                      (unsigned)scene.cut, (unsigned)scene.waited_ms, (unsigned)scene.wait_max_ms,
                      light >= 0 ? chr_light_names[light] : "other", (int)scene.hour, (unsigned)scene.night_talk,
                      (unsigned)scene.talk, (unsigned)chr_scenes_sooner());
    return XIAOTAI_OK;
}

/* DAY [QUIET <minutes> | SEEN <days> | MET <n> | TALKED <0|1>]: her own time and the once-a-day things (what she took
 * up last, how long she has been alone, her tea, the lamp, good night, the things on her desk tapped, the days to
 * remember); as if nobody had been with her for so many minutes, or the last day somebody was were so many days ago;
 * as if today were the n-th day since she met you (its card may come again); the first talk over, or still to come. */
static xiaotai_err_t day_verb(int argc, const char *const *argv, const xiaotai_reply_t *reply)
{
    uint32_t value = 0;
    if (argc == 2 && !strcmp(argv[0], "QUIET") && xiaotai_at_parse_u32(argv[1], 0, 100000, &value)) atomic_store(&quiet_asked, value + 1U);
    else if (argc == 2 && !strcmp(argv[0], "SEEN") && xiaotai_at_parse_u32(argv[1], 0, 10000, &value)) atomic_store(&seen_asked, value + 1U);
    else if (argc == 2 && !strcmp(argv[0], "MET") && xiaotai_at_parse_u32(argv[1], 1, 10000, &value)) {
        atomic_store(&met_asked, value + 1U);
        atomic_store(&again_asked, true);
    } else if (argc == 2 && !strcmp(argv[0], "TALKED") && xiaotai_at_parse_u32(argv[1], 0, 1, &value)) {
        chr_director_set_talked(value != 0U);
        atomic_store(&again_asked, true);
    } else if (argc) return XIAOTAI_ERR_INVALID_ARG;
    chr_scenes_info_t i;
    chr_scenes_info(&i);
    const char *const *names = chr_scene_names;
    const chr_room_days_t days = chr_room_days_now();
    const char *holiday = chr_holiday(i.day);
    xiaotai_at_printf(reply, "+CHARACTER: scene=%s day=%d hour=%d idle_ms=%u wait_ms=%u quiet_ms=%u recent=%s,%s teas=%u cup=%u "
                      "hot_ms=%u lamp=%u bedtime=%u seen=%d stored_seen=%d sooner_ms=%u met=%d card=%d talked=%d visits=%u "
                      "tap=%s,%u follow=%s resume=%s note_shut_ms=%u forgot=%u drowsy=%u season=%s moon=%d big_moon=%u snow=%u "
                      "fu=%u tree=%u outside=%u holiday=%s moment=%u beat=%u peeking=%u cake=%u candle=%u",
                      i.scene < CHR_SCENE_COUNT ? names[i.scene] : "?", (int)i.day, (int)i.hour, (unsigned)i.idle_ms,
                      (unsigned)i.wait_ms, (unsigned)i.quiet_ms, i.recent[0] < CHR_SCENE_COUNT ? names[i.recent[0]] : "?",
                      i.recent[1] < CHR_SCENE_COUNT ? names[i.recent[1]] : "?", (unsigned)i.teas, (unsigned)i.cup,
                      (unsigned)i.hot_ms, (unsigned)i.lamp_lit, (unsigned)i.bedtime, (int)i.seen_day,
                      (int)atomic_load(&seen_day), (unsigned)chr_scenes_sooner(), (int)atomic_load(&met_day),
                      (int)atomic_load(&card_day), atomic_load(&talked), (unsigned)i.visits,
                      i.tap_spot < CHR_SPOTS ? chr_spot_names[i.tap_spot] : "?", (unsigned)i.taps,
                      i.follow < CHR_SCENE_COUNT ? names[i.follow] : "?", i.resume < CHR_SCENE_COUNT ? names[i.resume] : "?",
                      (unsigned)i.note_shut_ms, (unsigned)i.lamp_forgot, (unsigned)i.drowsy,
                      days.season < CHR_SEASONS ? chr_season_names[days.season] : "?", (int)days.moon, (unsigned)days.big_moon,
                      (unsigned)days.snow, (unsigned)days.fu, (unsigned)days.tree, (unsigned)chr_room_has_outside(),
                      holiday ? holiday : "-", (unsigned)i.moment, (unsigned)i.beat, (unsigned)i.peeking, (unsigned)i.cake, (unsigned)i.candle);
    return XIAOTAI_OK;
}

static xiaotai_err_t cue_verb(int argc, const char *const *argv, const xiaotai_reply_t *reply)
{
    (void)reply;
    const chr_cue_t cue = chr_cue_find(argv[0]);
    uint32_t value = 0;
    if (cue == CHR_CUE_NONE || (argc > 1 && !xiaotai_at_parse_u32(argv[1], 0, 100, &value))) return XIAOTAI_ERR_INVALID_ARG;
    chr_director_cue(cue, (int32_t)value);
    return XIAOTAI_OK;
}

/* SHOW <mood> [<phase 0..3> [<conditions> [<seconds>]]]: what the bench wants to look at. */
static xiaotai_err_t show_verb(int argc, const char *const *argv, const xiaotai_reply_t *reply)
{
    (void)reply;
    uint32_t phase = 0, bits = 0, seconds = 8;
    if (!chr_mood_name(0) || strcmp(chr_mood_name(chr_mood_find(argv[0])), argv[0]) ||
        (argc > 1 && !xiaotai_at_parse_u32(argv[1], 0, 3, &phase)) ||
        (argc > 2 && !xiaotai_at_parse_u32(argv[2], 0, 255, &bits)) ||
        (argc > 3 && !xiaotai_at_parse_u32(argv[3], 0, 600, &seconds))) return XIAOTAI_ERR_INVALID_ARG;
    atomic_store(&shown, (uint32_t)chr_mood_find(argv[0]) | phase << 8 | bits << 16);
    const uint32_t until = (uint32_t)(xiaotai_time_us() / 1000) + seconds * 1000U;
    atomic_store(&shown_until, seconds ? (until ? until : 1U) : 0U);
    return XIAOTAI_OK;
}

bool chr_director_share(void) { return !atomic_load_explicit(&alone, memory_order_relaxed); }

/* SHARE <0|1>: painting on one core or shared with the second, to measure what sharing gives. */
static xiaotai_err_t share_verb(int argc, const char *const *argv, const xiaotai_reply_t *reply)
{
    (void)argc;
    (void)reply;
    uint32_t on = 0;
    if (!xiaotai_at_parse_u32(argv[0], 0, 1, &on)) return XIAOTAI_ERR_INVALID_ARG;
    atomic_store(&alone, !on);
    return XIAOTAI_OK;
}

xiaotai_err_t chr_director_init(void)
{
    atomic_store(&conditions, xiaotai_module_present("platform") ? CHR_CONNECTING : 0U);
    atomic_store(&cues, 0U);
    atomic_store(&shown_until, 0U);
    atomic_store(&alone, false);
    atomic_store(&sentence_in, 0U);
    atomic_store(&sentence_out, 0U);
    last_volume = -1;
    been_online = talking = false;
    atomic_store(&bound, false);
    atomic_store(&online, false);
    atomic_store(&wake_word_ms, 0U);
    atomic_store(&scene_asked, 0U);
    atomic_store(&light_asked, 0U);
    atomic_store(&faked, false);
    atomic_store(&fake_day, 0);
    atomic_store(&quiet_asked, 0U);
    atomic_store(&seen_asked, 0U);
    atomic_store(&met_asked, 0U);
    atomic_store(&again_asked, false);
    atomic_store(&met_day, MET_UNKNOWN);
    atomic_store(&seen_day, MET_UNKNOWN);
    atomic_store(&card_day, MET_UNKNOWN);
    atomic_store(&talked, -1);
    static const xiaotai_kv_read_t read[] = {{.kind = XIAOTAI_KV_READ_INT, .key = MET_KEY, .int_type = XIAOTAI_KV_I32},
                                             {.kind = XIAOTAI_KV_READ_INT, .key = SEEN_KEY, .int_type = XIAOTAI_KV_I32},
                                             {.kind = XIAOTAI_KV_READ_INT, .key = CARD_KEY, .int_type = XIAOTAI_KV_I32},
                                             {.kind = XIAOTAI_KV_READ_INT, .key = TALKED_KEY, .int_type = XIAOTAI_KV_I32}};
    if (xiaotai_kv_read_async(MET_SPACE, read, 4, met_read, NULL) != XIAOTAI_OK) {
        atomic_store(&met_day, MET_NEVER);
        atomic_store(&seen_day, MET_NEVER);
        atomic_store(&card_day, MET_NEVER);
        atomic_store(&talked, 0);
    }
    for (size_t i = 0; i < sizeof(events) / sizeof(events[0]); ++i) {
        const xiaotai_err_t err = xiaotai_event_subscribe(events[i], on_event, NULL);
        if (err != XIAOTAI_OK) return err;
    }
    static const xiaotai_at_verb_t verbs[] = {
        {.run = state_verb},
        {.word = "CUE", .min_args = 1, .max_args = 2, .run = cue_verb, .usage = "<name> [<value>]"},
        {.word = "SHOW", .min_args = 1, .max_args = 4, .run = show_verb,
         .usage = "<mood> [<phase> [<conditions> [<seconds>]]]"},
        {.word = "SHARE", .min_args = 1, .max_args = 1, .run = share_verb, .usage = "<0|1>"},
        {.word = "EVENT", .min_args = 1, .max_args = 1, .run = event_verb, .usage = "<scene|wave|next|peek|unmet>"},
        {.word = "DAY", .min_args = 0, .max_args = 2, .run = day_verb,
         .usage = "[QUIET <minutes> | SEEN <days> | MET <n> | TALKED <0|1>]"},
        {.word = "CLOCK", .min_args = 1, .max_args = 1, .run = clock_verb, .usage = "<hh:mm|off>"},
        {.word = "DATE", .min_args = 1, .max_args = 1, .run = date_verb, .usage = "<yyyy-mm-dd|off>"},
        {.word = "LIGHT", .min_args = 1, .max_args = 2, .run = light_verb, .usage = "<name> [<steps>]"},
        {.word = "ROOM", .min_args = 0, .max_args = 3, .run = room_verb, .usage = "[KEEP <x0> <x1> | FREE]"},
    };
    return xiaotai_at_verbs_register("AT+CHARACTER", verbs, sizeof(verbs) / sizeof(verbs[0]));
}
