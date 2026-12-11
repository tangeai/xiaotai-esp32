// SPDX-License-Identifier: MIT
/* theme_character_director: what the events of the device do to the
 * character: each raises or clears the condition, or queues the reaction, it
 * should. Events are written here as the character knows them, by their
 * text; that the texts are the ones the emitting units publish is checked
 * where those units may be seen (tests/sdk/integration/character_events_test.c). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "chr.h"
#include "chr_director.h"
#include "chr_internal.h"
#include "chr_pack_host.h"
#include "chr_room.h"
#include "chr_scene.h"
#include "chr_sprites.h"
#include "xiaotai/framework.h"
#include "xiaotai/port/os.h"

static int failures;

#define CHECK(cond)                                                                   \
    do {                                                                              \
        if (!(cond)) {                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #cond);  \
            ++failures;                                                               \
        }                                                                             \
    } while (0)

static uint32_t clock_ms(void) { return (uint32_t)(xiaotai_time_us() / 1000); }
/* What waits for her, as she takes it some time after the last event. */
static uint32_t waiting(uint32_t later_ms) { return chr_director_take_cues(NULL, clock_ms() + later_ms); }
static uint32_t bit(chr_cue_t cue) { return 1U << cue; }
static bool queued(chr_cue_t cue) { return (waiting(0) & bit(cue)) != 0; }

/* She is not on the screen all the time. Of what happens meanwhile the last thing waits for her, and not
 * for long; the greeting waits until she is there. */
static void test_waiting(void)
{
    chr_director_set(~0U, false);
    (void)waiting(0);
    /* Whatever else happens before the first page she is on, she greets. */
    chr_director_handle("system.started", 0, "");
    chr_director_handle("input.rejected", 0, "talk.start");
    CHECK(waiting(600000) == bit(CHR_CUE_GREET) && waiting(0) == 0);
    chr_director_handle("system.started", 0, "");
    chr_director_handle("input.rejected", 0, "talk.start");
    CHECK(waiting(0) == bit(CHR_CUE_GREET) && waiting(0) == 0);
    /* The last of several. */
    chr_director_handle("input.rejected", 0, "talk.start");
    chr_director_handle("alarm.ringing", 0, "");
    CHECK(waiting(0) == bit(CHR_CUE_NOD) && waiting(0) == 0);
    /* For some seconds; then it is over. */
    chr_director_cue(CHR_CUE_STRETCH, 0);
    CHECK(waiting(4000) == bit(CHR_CUE_STRETCH));
    chr_director_cue(CHR_CUE_STRETCH, 0);
    CHECK(waiting(6000) == 0 && waiting(0) == 0);
    chr_director_cue(CHR_CUE_STRETCH, 0);
    CHECK(waiting(24 * 3600 * 1000) == 0);
    chr_director_cue(CHR_CUE_STRETCH, 0);
    CHECK(waiting(30U * 24U * 3600U * 1000U) == 0);
    /* A step that read its time just before the event takes it all the same. */
    chr_director_cue(CHR_CUE_STRETCH, 0);
    CHECK(waiting((uint32_t)-20) == bit(CHR_CUE_STRETCH));
}

static void no_line(void *ctx, const char *line)
{
    (void)ctx;
    (void)line;
}

/* On a device with a service: the director as the framework brings it up. */
static void test_device(void)
{
    static const xiaotai_module_t platform = {.name = "platform", .init = chr_director_init};
    static const xiaotai_module_t *const modules[] = {&platform};
    static const xiaotai_application_t app = {.name = "app"};
    static const xiaotai_application_t *const apps[] = {&app};
    const xiaotai_framework_config_t config = {.modules = modules, .module_count = 1, .applications = apps,
                                               .application_count = 1, .home = "app"};
    const xiaotai_reply_t reply = {.write = no_line};
    CHECK(xiaotai_framework_start(&config) == XIAOTAI_OK);
    /* The first time the service is reached is part of the start, which she greets. */
    CHECK(xiaotai_command_run("AT+CHARACTER", &reply, 1000) == XIAOTAI_OK);
    CHECK(chr_director_conditions() == CHR_CONNECTING && waiting(0) == bit(CHR_CUE_GREET));
    chr_director_handle("net.up", 0, "");
    CHECK(chr_director_conditions() == CHR_CONNECTING);
    chr_director_handle("platform.online", 0, "");
    CHECK(chr_director_conditions() == 0 && waiting(0) == 0);
    /* Lost before her eyes, and found again. */
    chr_director_handle("net.down", 0, "");
    CHECK(chr_director_conditions() == CHR_OFFLINE && waiting(0) == bit(CHR_CUE_SHIVER));
    chr_director_handle("net.up", 0, "");
    CHECK(chr_director_conditions() == CHR_CONNECTING && waiting(0) == 0);
    chr_director_handle("platform.online", 0, "");
    CHECK(chr_director_conditions() == 0 && waiting(0) == bit(CHR_CUE_CHEER));
    /* Lost behind another page, which went with the loss: the return does not begin with a frown. */
    chr_director_handle("net.down", 0, "");
    chr_director_handle("net.up", 0, "");
    CHECK(waiting(0) == 0);
    chr_director_handle("platform.online", 0, "");
    CHECK(waiting(0) == bit(CHR_CUE_CHEER));
    /* In a talk, on whatever page it is, neither is hers to show, then or afterwards. */
    chr_director_handle("ai_talk.state", 4, "");
    chr_director_handle("net.down", 0, "");
    chr_director_handle("net.up", 0, "");
    chr_director_handle("platform.online", 0, "");
    CHECK(chr_director_conditions() == 0 && waiting(0) == 0);
    chr_director_handle("platform.offline", 0, "");
    chr_director_handle("ai_talk.state", CHR_DIRECTOR_TALK_ENDING, "");
    chr_director_handle("platform.online", 0, "");
    CHECK(waiting(0) == 0);
    chr_director_handle("ai_talk.state", 0, "");
    chr_director_handle("net.down", 0, "");
    CHECK(waiting(0) == bit(CHR_CUE_SHIVER));
    chr_director_handle("net.up", 0, "");
    chr_director_handle("platform.online", 0, "");
    CHECK(waiting(0) == bit(CHR_CUE_CHEER) && chr_director_conditions() == 0);
    /* What the bench looks at is over when its time is, for good: not again when the clock's difference
     * has turned round. */
    uint32_t packed = 0;
    CHECK(xiaotai_command_run("AT+CHARACTER SHOW happy 0 0 1", &reply, 1000) == XIAOTAI_OK);
    const uint32_t now = clock_ms();
    CHECK(chr_director_shown(now, &packed) && (packed & 0xFFU) == chr_mood_find("happy"));
    CHECK(!chr_director_shown(now + 1500U, &packed));
    CHECK(!chr_director_shown(now + 5000U + 0x80000000U, &packed) && !chr_director_shown(now, &packed));
    xiaotai_framework_reset();
}

/* The end of a talk from the device to the mouth: the service is done with it (its page shows none any
 * more), but the last sentence is still being received and played. */
static void test_last_words(void)
{
    size_t size = 0;
    const void *pack = chr_host_pack(&size);
    chr_t *c = malloc(chr_size());
    chr_rect_t damage[CHR_DAMAGE_MAX];
    chr_info_t info;
    CHECK(c && chr_init(c, 1024, 600, 3, pack, size));
    chr_set_phase(c, CHR_PHASE_SPEAKING);
    chr_director_handle("ai_talk.state", 4, "");
    for (int i = 0; i < 60; ++i) {
        chr_set_conditions(c, chr_director_conditions());
        chr_set_envelope(c, 0, 9000);
        (void)chr_step(c, 33, damage);
    }
    /* ENDING: the page goes back to none, the voice goes on, with a gap longer than a pause in it. */
    chr_director_handle("ai_talk.state", CHR_DIRECTOR_TALK_ENDING, "");
    chr_set_phase(c, CHR_PHASE_IDLE);
    unsigned open = 0, shut = 0;
    bool waved = false;
    for (int i = 0; i < 120; ++i) {
        const bool voice = i < 40 || i >= 80;
        chr_set_conditions(c, chr_director_conditions());
        chr_set_envelope(c, 0, voice ? 9000 : 0);
        (void)chr_step(c, 33, damage);
        chr_inspect(c, &info);
        if (voice && (i < 40 || i > 82)) open += info.mouth_open > 0;
        if (i > 50 && i < 80) shut += info.mouth_open == 0;
        waved |= info.cue == CHR_CUE_BYE;
    }
    CHECK(open == 40U + 37U && shut == 29U && !waved);
    /* Over: she is still when the voice is, and then says goodbye. */
    chr_director_handle("ai_talk.state", 0, "");
    for (int i = 0; i < 30; ++i) {
        chr_set_conditions(c, chr_director_conditions());
        chr_set_envelope(c, 0, 0);
        (void)chr_step(c, 33, damage);
        chr_inspect(c, &info);
        waved |= info.cue == CHR_CUE_BYE;
    }
    CHECK(waved && info.mouth_open == 0 && !info.parting);
    free(c);
}

/* The sentences an answer tells of wait for her in their order, with where each begins and what it brings, the
 * beginning and the end of an expression the AI asked for too; those of a talk that is over do not. */
static void test_sentences(void)
{
    int32_t begin = 0;
    size_t mood = 0;
    while (chr_director_take_sentence(&begin, &mood)) {}
    static const int32_t begins[] = {0, 1500, -1, CHR_SENTENCE_NOW, CHR_SENTENCE_OWN, 600000};
    static const char *const faces[] = {"comfort", "serious", "neutral", "happy", "gentle", "excited"};
    for (size_t i = 0; i < 6; ++i) chr_director_handle("companion.sentence", begins[i], faces[i]);
    for (size_t i = 0; i < 6; ++i) {
        CHECK(chr_director_take_sentence(&begin, &mood));
        CHECK(begin == begins[i] && mood == chr_mood_find(faces[i]));
    }
    CHECK(!chr_director_take_sentence(&begin, &mood));
    chr_director_handle("companion.sentence", -7, "happy");
    CHECK(chr_director_take_sentence(&begin, &mood) && begin == -1);
    /* Told while she was not on the screen, then the talk is over: none is left for her when she is back. The next
     * talk's are hers. */
    chr_director_handle("ai_talk.state", 4, "");
    chr_director_handle("companion.sentence", 0, "comfort");
    chr_director_handle("companion.sentence", 1500, "serious");
    chr_director_handle("ai_talk.state", CHR_DIRECTOR_TALK_ENDING, "");
    chr_director_handle("ai_talk.state", 0, "");
    CHECK(!chr_director_take_sentence(&begin, &mood));
    for (int i = 0; i < 10; ++i) chr_director_handle("companion.sentence", i, "happy");
    for (int i = 0; i < 8; ++i) CHECK(chr_director_take_sentence(&begin, &mood) && begin == i);
    CHECK(!chr_director_take_sentence(&begin, &mood));
    chr_director_handle("ai_talk.state", 0, "");
    chr_director_handle("companion.sentence", 0, "serious");
    CHECK(chr_director_take_sentence(&begin, &mood) && mood == chr_mood_find("serious"));
    CHECK(!chr_director_take_sentence(&begin, &mood));
}

/* Her day in her room, in scenes: how long each plays, what ends it, what she says, and which she wakes to. */
static void play_for(chr_t *c, const chr_scene_now_t *now, uint32_t ms)
{
    chr_rect_t damage[CHR_DAMAGE_MAX];
    for (uint32_t t = 0; t < ms; t += 40U) {
        (void)chr_scenes_step(40, now);
        (void)chr_step(c, 40, damage);
    }
}

static void test_scenes(void)
{
    size_t size = 0;
    const void *pack = chr_host_pack(&size);
    chr_t *c = malloc(chr_size());
    CHECK(c && chr_init(c, 1024, 600, 3, pack, size));
    chr_seat(c, 512, 555);
    chr_scene_now_t now = {.hour = 20, .minute = 0, .day = 100, .seen_day = -1};
    chr_scenes_start(c, &now);
    const char *said = NULL, *hint = NULL;
    /* The first meeting plays through: she has met you, and her question stays until it is answered. */
    chr_scenes_play(CHR_SCENE_MEET);
    play_for(c, &now, 15000);
    chr_scenes_lines(&said, &hint);
    CHECK(!chr_scenes_playing() && chr_scenes_met() && !chr_scenes_met() && said && hint && !chr_directed(c));
    now.touched = true;
    play_for(c, &now, 40);
    now.touched = false;
    chr_scenes_lines(&said, &hint);
    CHECK(!said && !hint);
    /* Spoken to before she has bowed: who she is, for a moment, and then she listens. */
    chr_scenes_play(CHR_SCENE_MEET);
    play_for(c, &now, 2000);
    now.talk = true;
    play_for(c, &now, 200);
    chr_scenes_lines(&said, &hint);
    CHECK(chr_scenes_playing() == CHR_SCENE_MEET && said && !strcmp(said, "我是小钛。以后，请多指教。"));
    play_for(c, &now, 600);
    chr_scenes_lines(&said, &hint);
    CHECK(!chr_scenes_playing() && chr_scenes_met() && !said);
    /* Any other scene a talk ends at once. */
    chr_scenes_play(CHR_SCENE_WAKE_TOUCH);
    play_for(c, &now, 40);
    CHECK(!chr_scenes_playing() && !chr_directed(c));
    now.talk = false;
    /* The screen goes dark over six seconds, fading in the last three; asleep, she stays so. */
    uint32_t fade = 0;
    CHECK(chr_scenes_farewell(&fade) == 6000U && fade == 3000U && chr_scenes_playing() == CHR_SCENE_DOZE);
    play_for(c, &now, 6200);
    CHECK(!chr_scenes_playing() && chr_directed(c));
    /* The first waking of a morning (B), and later that day a touch's (A). */
    now.hour = 7;
    chr_scenes_woken(600000, false, &now);
    CHECK(chr_scenes_playing() == CHR_SCENE_WAKE_MORNING);
    play_for(c, &now, 8000);
    CHECK(!chr_scenes_playing() && !chr_directed(c));
    (void)chr_scenes_farewell(NULL);
    play_for(c, &now, 6200);
    chr_scenes_woken(600000, false, &now);
    CHECK(chr_scenes_playing() == CHR_SCENE_WAKE_TOUCH);
    /* Somebody comes while she is still nodding off: she stays awake. */
    play_for(c, &now, 8000);
    (void)chr_scenes_farewell(NULL);
    chr_scenes_stay();
    CHECK(!chr_scenes_playing() && !chr_directed(c));
    /* The screen dark for a moment only: nothing to wake from. The wake word: she only looks up. */
    chr_scenes_woken(1000, false, &now);
    CHECK(!chr_scenes_playing());
    chr_scenes_woken(1000, true, &now);
    CHECK(chr_scenes_playing() == CHR_SCENE_WAKE_WORD);
    play_for(c, &now, 600);
    CHECK(!chr_scenes_playing());
    /* Late at night: a yawn on the way to sleep, the waking half asleep (C), and the screen dark a minute after. */
    now.hour = 23;
    play_for(c, &now, 40);
    CHECK(chr_scenes_farewell(&fade) == 6000U && chr_scenes_playing() == CHR_SCENE_NIGHT);
    play_for(c, &now, 6200);
    chr_scenes_woken(600000, false, &now);
    CHECK(chr_scenes_playing() == CHR_SCENE_WAKE_LATE);
    play_for(c, &now, 6000);
    CHECK(!chr_scenes_playing() && chr_scenes_sooner() == 60000U);
    now.talk = true;
    play_for(c, &now, 40);
    CHECK(chr_scenes_sooner() == 0U);
    /* The talk over, a minute later she falls asleep, and the timeout that began it stays while she does. */
    now.talk = false;
    play_for(c, &now, 40);
    CHECK(chr_scenes_sooner() == 60000U);
    (void)chr_scenes_farewell(NULL);
    play_for(c, &now, 3000);
    CHECK(chr_scenes_playing() == CHR_SCENE_NIGHT && chr_scenes_sooner() == 60000U);
    play_for(c, &now, 3200);
    CHECK(!chr_scenes_playing() && chr_scenes_sooner() == 60000U);
    /* Woken by her name late at night, the same minute. */
    chr_scenes_woken(600000, true, &now);
    play_for(c, &now, 600);
    CHECK(chr_scenes_sooner() == 60000U);
    now = (chr_scene_now_t){.hour = 9, .day = 101, .seen_day = -1};
    play_for(c, &now, 40);
    CHECK(chr_scenes_sooner() == 0U);
    /* A page that came before the clock: when the hour is known, its light comes in a moment, even while she moves,
     * not over a minute while she keeps still. */
    CHECK(chr_room_carried(1024, 600));
    chr_scene_now_t blind = {.hour = -1, .minute = -1, .day = -1, .seen_day = -1};
    chr_scenes_start(c, &blind);
    play_for(c, &blind, 40);
    CHECK(chr_room_target_named() == CHR_LIGHT_PAINTED);
    blind.hour = 1;
    play_for(c, &blind, 40);
    CHECK(chr_room_target_named() == CHR_LIGHT_LATE);
    for (int i = 0; i < 8; ++i) (void)chr_room_step(150, false);
    CHECK(!chr_room_changing());
    /* Later hours go by and by, and only while she keeps still. */
    blind.hour = 7;
    play_for(c, &blind, 40);
    for (int i = 0; i < 8; ++i) (void)chr_room_step(2400, false);
    CHECK(chr_room_changing() && chr_room_target_named() == CHR_LIGHT_MORNING);
    /* Come on after days without anybody (in the first two minutes): "很久不见" in the light of the hour, which comes as
     * it begins. */
    chr_scenes_unseen();
    chr_scene_now_t back = {.hour = -1, .minute = -1, .day = -1, .seen_day = 10};
    chr_scenes_start(c, &back);
    play_for(c, &back, 40);
    back.hour = 2;
    back.day = 20;
    play_for(c, &back, 40);
    CHECK(chr_scenes_playing() == CHR_SCENE_AWAY && chr_room_target_named() == CHR_LIGHT_LATE);
    chr_scenes_play(CHR_SCENE_NONE);
    chr_room_close();
    free(c);
}

/* Steps until `scene` plays (true), or `ms` have gone by. */
static bool play_until(chr_t *c, const chr_scene_now_t *now, chr_scene_t scene, uint32_t ms)
{
    chr_rect_t damage[CHR_DAMAGE_MAX];
    for (uint32_t t = 0; t < ms; t += 40U) {
        if (chr_scenes_playing() == scene) return true;
        (void)chr_scenes_step(40, now);
        (void)chr_step(c, 40, damage);
    }
    return chr_scenes_playing() == scene;
}

static bool small(chr_scene_t scene) { return scene == CHR_SCENE_BLINK || scene == CHR_SCENE_TILT || scene == CHR_SCENE_HUM; }

/* A finger comes down on the page and goes up. */
static void press(chr_t *c, chr_scene_now_t *now)
{
    now->pressed = true;
    play_for(c, now, 40);
    now->pressed = false;
}

/* Her own time (08 第五节) and the things of a day that happen once: what she takes up and when, how she puts it down,
 * her tea, and the scenes of somebody coming back, the lamp at dusk and good night. */
static void test_own_time(void)
{
    size_t size = 0;
    const void *pack = chr_host_pack(&size);
    chr_t *c = malloc(chr_size());
    CHECK(c && chr_init(c, 1024, 600, 3, pack, size));
    chr_seat(c, 512, 555);
    chr_scene_now_t now = {.hour = 11, .minute = 0, .day = 300, .seen_day = -1};
    CHECK(chr_room_carried(1024, 600));
    chr_scenes_start(c, &now);
    chr_scenes_info_t info;
    /* Between scenes the cup and the shut notebook are on her desk. */
    CHECK(c->props == (CHR_PROP_CUP | CHR_PROP_NOTE_SHUT));
    /* Left alone, she takes something up after 20-40 s: in the late morning, a book, her notebook or the window. */
    chr_scenes_info(&info);
    CHECK(info.wait_ms >= 20000U && info.wait_ms <= 40000U);
    play_for(c, &now, 19000);
    CHECK(!chr_scenes_playing() || small(chr_scenes_playing()));     /* (halfway, now and then, a small thing) */
    play_for(c, &now, 21500);
    const chr_scene_t first = chr_scenes_playing();
    CHECK(first == CHR_SCENE_READ || first == CHR_SCENE_WRITE || first == CHR_SCENE_WINDOW);
    /* Somebody comes: she puts it down within 0.4 s, and does not take anything up again while a talk lasts. */
    press(c, &now);
    play_for(c, &now, 420);
    CHECK(!chr_scenes_playing() && !chr_directed(c) && c->props == (CHR_PROP_CUP | CHR_PROP_NOTE_SHUT));
    now.talk = true;
    play_for(c, &now, 45000);
    CHECK(!chr_scenes_playing());
    now.talk = false;
    /* Never one of the last two. */
    chr_scene_t last[2] = {first, CHR_SCENE_NONE};
    for (int i = 0; i < 6; ++i) {
        chr_scenes_next();
        play_for(c, &now, 40);
        const chr_scene_t next = chr_scenes_playing();
        CHECK(next && next != last[0] && next != last[1]);
        last[1] = last[0];
        last[0] = next;
        press(c, &now);
        play_for(c, &now, 420);
        CHECK(!chr_scenes_playing());
    }
    /* Reading: the book's page turns now and then (a glint where the pack marks it); writing, the notebook lies open,
     * and is shut as she sits up. */
    chr_scenes_play(CHR_SCENE_READ);
    play_for(c, &now, 40);
    CHECK(c->directed && c->direct_gesture == CHR_GESTURE_READ);
    chr_scenes_play(CHR_SCENE_WRITE);
    play_for(c, &now, 40);
    CHECK(c->props == (CHR_PROP_CUP | CHR_PROP_NOTE_OPEN));
    press(c, &now);
    play_for(c, &now, 420);
    CHECK(!chr_scenes_playing() && c->props == (CHR_PROP_CUP | CHR_PROP_NOTE_SHUT));

    /* Afternoon tea comes first between 3 and 5: the cup goes from the desk to her hands, steams, is blown on while it
     * is hot, and goes back to its saucer; a cup holds two, and three cups a day are all. */
    now.hour = 15;
    chr_scenes_next();
    play_for(c, &now, 40);
    CHECK(chr_scenes_playing() == CHR_SCENE_TEA && !(c->props & CHR_PROP_CUP) && c->steam_want == 1.0f);
    play_for(c, &now, 2900);
    CHECK(c->lean_want == 1.0f);
    play_for(c, &now, 1500);
    CHECK(c->steam_want == 0.0f);
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 16000));
    chr_scenes_info(&info);
    CHECK(info.teas == 1U && info.cup == 1U && info.hot_ms > 0U && (c->props & CHR_PROP_CUP) && c->steam_want == 1.0f);
    chr_scenes_play(CHR_SCENE_TEA);
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 16000));
    chr_scenes_info(&info);
    CHECK(info.teas == 2U && info.cup == 0U);
    /* The screen dark for ten minutes: the pot has gone cold in it. */
    CHECK(info.hot_ms > 0U);
    (void)chr_scenes_farewell(NULL);
    play_for(c, &now, 6200);
    chr_scenes_pass(600000);
    chr_scenes_woken(600000, false, &now);
    chr_scenes_info(&info);
    CHECK(info.hot_ms == 0U);
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 8000));
    /* A cup of tea cut short by a talk is put down, quickly, and was not drunk if she had not sipped yet. */
    chr_scenes_play(CHR_SCENE_TEA);
    play_for(c, &now, 1000);
    now.talk = true;
    play_for(c, &now, 440);
    CHECK(!chr_scenes_playing() && (c->props & CHR_PROP_CUP));
    now.talk = false;
    play_for(c, &now, 40);
    chr_scenes_info(&info);
    CHECK(info.teas == 3U && info.cup == 2U);
    for (int i = 0; i < 8; ++i) {
        chr_scenes_next();
        play_for(c, &now, 40);
        CHECK(chr_scenes_playing() && chr_scenes_playing() != CHR_SCENE_TEA);
        chr_scenes_play(CHR_SCENE_NONE);
    }
    /* At dusk only the window, again and again. */
    now.hour = 17;
    for (int i = 0; i < 3; ++i) {
        chr_scenes_next();
        play_for(c, &now, 40);
        CHECK(chr_scenes_playing() == CHR_SCENE_WINDOW);
        chr_scenes_play(CHR_SCENE_NONE);
    }
    now.hour = 15;

    /* Half an hour alone, and a finger on the page: she is glad you came (after what she held is put down): the second
     * time today, "又来啦？"; the third, "今天好黏人呀。". A talk cuts it. */
    chr_scenes_play(CHR_SCENE_READ);
    chr_scenes_quiet(31);
    press(c, &now);
    CHECK(play_until(c, &now, CHR_SCENE_BACK, 500));
    play_for(c, &now, 400);
    const char *said = NULL, *hint = NULL;
    chr_scenes_lines(&said, &hint);
    chr_scenes_info(&info);
    CHECK(info.visits == 2U && said && !strcmp(said, "又来啦？"));
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 3000));
    chr_scenes_quiet(31);
    press(c, &now);
    play_for(c, &now, 400);
    chr_scenes_lines(&said, &hint);
    CHECK(chr_scenes_playing() == CHR_SCENE_BACK && said && !strcmp(said, "今天好黏人呀。"));
    now.talk = true;
    play_for(c, &now, 40);
    CHECK(!chr_scenes_playing());
    now.talk = false;
    /* Called to a talk after half an hour, she simply listens. */
    chr_scenes_quiet(31);
    now.talk = true;
    play_for(c, &now, 400);
    CHECK(!chr_scenes_playing());
    now.talk = false;
    play_for(c, &now, 40);

    /* Days without anybody: "你回来了。", then a question that stays; somebody's day is kept. */
    chr_scenes_unseen();
    now.seen_day = now.day - 5;
    press(c, &now);
    CHECK(chr_scenes_playing() == CHR_SCENE_AWAY);
    play_for(c, &now, 2000);
    chr_scenes_lines(&said, &hint);
    CHECK(said && !strcmp(said, "你回来了。") && chr_scenes_seen_day() == now.day);
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 5000));
    chr_scenes_lines(&said, &hint);
    CHECK(said && !strcmp(said, "最近还好吗？"));
    /* Only after days: two days is not long. */
    chr_scenes_unseen();
    now.seen_day = now.day - 2;
    press(c, &now);
    CHECK(!chr_scenes_playing());
    /* Woken after days, she wakes first, and then it is "很久不见". */
    chr_scenes_unseen();
    now.seen_day = now.day - 4;
    (void)chr_scenes_farewell(NULL);
    play_for(c, &now, 6200);
    chr_scenes_woken(600000, false, &now);
    CHECK(chr_scenes_playing() == CHR_SCENE_WAKE_TOUCH && play_until(c, &now, CHR_SCENE_AWAY, 8000));
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 8000));
    now.seen_day = now.day;
    press(c, &now);     /* (her question answered) */

    /* At six in the evening, with the room still in daylight: she looks out as it darkens, turns on the lamp, and the
     * evening's light comes; once a day. */
    now.hour = 17;
    play_for(c, &now, 40);
    CHECK(chr_room_target_named() == CHR_LIGHT_DAY);
    now.hour = 18;
    play_for(c, &now, 40);
    chr_scenes_info(&info);
    /* (One evening in four she forgets it, and sees the dark when somebody comes: test_events().) */
    CHECK(chr_scenes_playing() == CHR_SCENE_LAMP || info.lamp_forgot);
    if (info.lamp_forgot) press(c, &now);
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 7000));
    chr_scenes_info(&info);
    CHECK(info.lamp_lit && !info.lamp_forgot && chr_room_target_named() == CHR_LIGHT_EVENING);
    play_for(c, &now, 40);
    CHECK(chr_scenes_playing() != CHR_SCENE_LAMP);
    /* A page that comes on in the evening is lit already: no lamp to turn on. */
    now.day += 1;
    chr_scenes_start(c, &now);
    play_for(c, &now, 40);
    CHECK(chr_scenes_playing() != CHR_SCENE_LAMP);

    /* Late in the evening a talk that says good night: she says it too, the lamp goes out, and the screen goes dark in
     * a moment; then she sleeps. Not in the afternoon. */
    now.hour = 22;
    now.talk = true;
    play_for(c, &now, 400);
    now.goodnight = true;
    play_for(c, &now, 40);
    now.talk = false;
    play_for(c, &now, 40);
    now.goodnight = false;
    CHECK(chr_scenes_playing() == CHR_SCENE_GOODNIGHT);
    play_for(c, &now, 100);
    chr_scenes_lines(&said, &hint);
    CHECK(said && (!strcmp(said, "晚安，明天见。") || !strcmp(said, "晚安，做个好梦。")) && chr_scenes_sooner() == 0U);
    /* She waves with sleepy eyes: half open, over the picture's own (in the evening too, not only late at night). */
    play_for(c, &now, 700);
    {
        const unsigned half = chr_pack_slot(&c->pack, SL_HEAD + H_EYE_L + 4U);
        unsigned drawn = 0;
        for (unsigned i = 0; i < c->item_count; ++i)
            if (c->items[i].sprite && c->items[i].as.blit.id == half) ++drawn;
        CHECK(c->pose == CHR_GESTURE_WAVE && drawn);
    }
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 4000));
    play_for(c, &now, 80);
    chr_scenes_info(&info);
    CHECK(info.bedtime && chr_scenes_sooner() == 1000U && chr_room_target_named() != CHR_LIGHT_EVENING);
    CHECK(chr_scenes_farewell(NULL) >= 3000U && chr_scenes_playing() == CHR_SCENE_BEDTIME && chr_scenes_sooner() == 1000U);
    play_for(c, &now, 3200);
    CHECK(!chr_scenes_playing() && chr_directed(c));
    chr_scenes_woken(600000, false, &now);
    chr_scenes_info(&info);
    CHECK(!info.bedtime && chr_scenes_sooner() == 0U);
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 8000));
    /* Good night, and then a finger on the page (during it or after): she stays up. */
    chr_scenes_play(CHR_SCENE_GOODNIGHT);
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 4000) && chr_scenes_sooner() == 1000U);
    press(c, &now);
    CHECK(chr_scenes_sooner() == 0U);
    chr_scenes_play(CHR_SCENE_GOODNIGHT);
    play_for(c, &now, 1000);
    press(c, &now);
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 4000) && chr_scenes_sooner() == 0U);
    now.hour = 16;
    now.talk = true;
    play_for(c, &now, 400);
    now.goodnight = true;
    play_for(c, &now, 40);
    now.talk = false;
    play_for(c, &now, 40);
    now.goodnight = false;
    CHECK(chr_scenes_playing() != CHR_SCENE_GOODNIGHT);
    chr_room_close();
    free(c);
}

/* The words the caption shows are these. */
static bool said_is(const char *expected)
{
    const char *said = NULL, *hint = NULL;
    chr_scenes_lines(&said, &hint);
    return said && expected && !strcmp(said, expected);
}

/* Taps on the things in her room, the days to remember, and how one thing joins the next (08 第六节、第七节). */
static void test_events(void)
{
    size_t size = 0;
    const void *pack = chr_host_pack(&size);
    chr_t *c = malloc(chr_size());
    CHECK(c && chr_init(c, 1024, 600, 3, pack, size));
    chr_seat(c, 512, 555);
    chr_scene_now_t now = {.hour = 11, .minute = 0, .day = 700, .seen_day = 699, .met_day = 650, .card_day = -1};
    CHECK(chr_room_carried(1024, 600));
    chr_scenes_start(c, &now);
    play_for(c, &now, 40);
    chr_scenes_info_t info;
    const char *said = NULL, *hint = NULL;

    /* Where the things are: the cup and the notebook as they show on her desk, the lamp, the window; not her. */
    chr_rect_t cup, note, open;
    CHECK(chr_prop_box(c, CHR_PROP_CUP, &cup) && chr_prop_box(c, CHR_PROP_NOTE_SHUT, &note) &&
          !chr_prop_box(c, CHR_PROP_NOTE_OPEN, &open));
    const int16_t cup_x = (int16_t)(cup.x + cup.width / 2), cup_y = (int16_t)(cup.y + cup.height / 2);
    CHECK(chr_scenes_spot_at(cup_x, cup_y) == CHR_SPOT_CUP);
    CHECK(chr_scenes_spot_at((int16_t)(note.x + note.width / 2), (int16_t)(note.y + note.height / 2)) == CHR_SPOT_NOTE);
    chr_room_spots_t room;
    CHECK(chr_room_spots(&room) && room.lamp_x > 512 && room.window_x1 < 400);
    CHECK(chr_scenes_spot_at(room.lamp_x, room.lamp_y) == CHR_SPOT_LAMP);
    CHECK(chr_scenes_spot_at(120, 200) == CHR_SPOT_WINDOW);
    CHECK(chr_scenes_spot_at(512, 300) == CHR_SPOT_NONE && chr_scenes_spot_at(512, 420) == CHR_SPOT_NONE);

    /* 点茶杯: she holds her cup out to you (over one gone cold she only smiles), and it goes back to its saucer. */
    chr_scenes_info(&info);
    const bool full = info.cup > 0U && info.hot_ms > 0U;
    CHECK(chr_scenes_tap(CHR_SPOT_CUP) == CHR_TAP_TAKEN && chr_scenes_playing() == CHR_SCENE_TAP_CUP);
    play_for(c, &now, 1000);
    if (full) CHECK(c->direct_gesture == CHR_GESTURE_TEA_OFFER && !(c->props & CHR_PROP_CUP));
    else CHECK(c->direct_gesture == CHR_GESTURE_NONE && c->direct_eyes == CHR_EYES_SMILE && (c->props & CHR_PROP_CUP));
    chr_scenes_lines(&said, &hint);
    CHECK(said != NULL);
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 5000) && (c->props & CHR_PROP_CUP));
    chr_scenes_info(&info);
    CHECK(info.cup == (full ? info.cup : 0U));
    /* The same thing again: a glance, then nothing; a minute after the last tap on it, she answers again. */
    CHECK(chr_scenes_tap(CHR_SPOT_CUP) == CHR_TAP_GLANCE && !chr_scenes_playing());
    CHECK(chr_scenes_tap(CHR_SPOT_CUP) == CHR_TAP_IGNORED && !chr_scenes_playing());
    play_for(c, &now, 30000);
    CHECK(chr_scenes_tap(CHR_SPOT_CUP) == CHR_TAP_IGNORED);
    chr_scenes_play(CHR_SCENE_NONE);
    play_for(c, &now, 61000);
    chr_scenes_info(&info);
    CHECK(info.tap_spot == CHR_SPOT_CUP && info.taps == 4U);
    CHECK(chr_scenes_tap(CHR_SPOT_CUP) == CHR_TAP_TAKEN && play_until(c, &now, CHR_SCENE_TAP_CUP, 600));
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 5000));

    /* 点本子: she hugs it to her chest, blushing ("不许偷看！" or so); it is back on the desk shut, and stays so for five
     * minutes: she does not write meanwhile. */
    CHECK(chr_scenes_tap(CHR_SPOT_NOTE) == CHR_TAP_TAKEN);
    play_for(c, &now, 600);
    chr_scenes_lines(&said, &hint);
    CHECK(c->direct_gesture == CHR_GESTURE_HUG && !(c->props & (CHR_PROP_NOTE_SHUT | CHR_PROP_NOTE_OPEN)) && said);
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 4000) && (c->props & CHR_PROP_NOTE_SHUT));
    chr_scenes_info(&info);
    CHECK(info.note_shut_ms > 290000U);
    for (int i = 0; i < 10; ++i) {
        chr_scenes_next();
        play_for(c, &now, 40);
        CHECK(chr_scenes_playing() && chr_scenes_playing() != CHR_SCENE_WRITE);
        chr_scenes_play(CHR_SCENE_NONE);
    }

    /* 点台灯: it goes off and on again, she turns to it, and back to you: "别闹。" or so; the light is as it was. */
    const chr_light_t before = chr_room_target();
    CHECK(chr_scenes_tap(CHR_SPOT_LAMP) == CHR_TAP_TAKEN);
    play_for(c, &now, 120);
    CHECK(chr_room_target().lamp != before.lamp);
    play_for(c, &now, 400);
    CHECK(chr_room_target().lamp == before.lamp);
    play_for(c, &now, 400);
    CHECK(c->direct_gesture == CHR_GESTURE_LAMP);
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 4000) && chr_room_target().lamp == before.lamp);

    /* 点窗: she looks out, and says what she sees at that hour. */
    CHECK(chr_scenes_tap(CHR_SPOT_WINDOW) == CHR_TAP_TAKEN);
    play_for(c, &now, 200);
    CHECK(c->direct_gesture == CHR_GESTURE_WINDOW && (said_is("今天天气真好。") || said_is("云走得好慢。") || said_is("春天的风好舒服。")));
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 4000));

    /* Tapped while she reads: her eyes come up first, the book is put down, she answers, then reads on; a talk too
     * (not when it was longer than two minutes). */
    play_for(c, &now, 61000);
    chr_scenes_play(CHR_SCENE_READ);
    play_for(c, &now, 1000);
    press(c, &now);
    CHECK(c->direct_gesture == CHR_GESTURE_READ && c->direct_eyes == CHR_EYES_BRIGHT);
    CHECK(chr_scenes_tap(CHR_SPOT_WINDOW) == CHR_TAP_TAKEN && play_until(c, &now, CHR_SCENE_TAP_WINDOW, 500));
    chr_scenes_info(&info);
    CHECK(info.resume == CHR_SCENE_READ);
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 4000) && play_until(c, &now, CHR_SCENE_READ, 2500));
    play_for(c, &now, 1000);
    now.talk = true;
    play_for(c, &now, 5000);
    now.talk = false;
    play_for(c, &now, 1000);
    CHECK(!chr_scenes_playing() && play_until(c, &now, CHR_SCENE_READ, 6000));     /* (once she is still: 1.5 s) */
    now.talk = true;
    play_for(c, &now, 130000);
    now.talk = false;
    play_for(c, &now, 3000);
    CHECK(chr_scenes_playing() != CHR_SCENE_READ);
    chr_scenes_play(CHR_SCENE_NONE);

    /* After a long read, now and then she stretches, and has tea after that (not one of these every time). */
    bool stretched = false;
    for (int i = 0; i < 12 && !stretched; ++i) {
        chr_scenes_play(CHR_SCENE_READ);
        CHECK(play_until(c, &now, CHR_SCENE_NONE, 125000));
        chr_scenes_info(&info);
        CHECK(info.follow == CHR_SCENE_NONE || info.follow == CHR_SCENE_STRETCH);
        if (info.follow == CHR_SCENE_STRETCH) {
            CHECK(play_until(c, &now, CHR_SCENE_STRETCH, 6500));
            play_for(c, &now, 1500);
            CHECK(c->direct_gesture == CHR_GESTURE_STRETCH);
            stretched = true;
        }
    }
    CHECK(stretched);
    chr_scenes_play(CHR_SCENE_NONE);

    /* Small things while she waits, halfway through it now and then; they are not what she took up, and the wait goes
     * on after them. */
    unsigned smalls = 0;
    for (uint32_t t = 0; t < 900000U && smalls < 2U; t += 40U) {
        const chr_scene_t playing = chr_scenes_playing();
        if (small(playing)) {
            ++smalls;
            CHECK(play_until(c, &now, CHR_SCENE_NONE, 3000));
            chr_scenes_info(&info);
            CHECK(!small((chr_scene_t)info.recent[0]) && !small((chr_scene_t)info.recent[1]) && info.idle_ms > 0U);
        } else if (playing) chr_scenes_play(CHR_SCENE_NONE);
        play_for(c, &now, 40);
    }
    CHECK(smalls == 2U);

    /* Late at night, a yawn at the end of something: drowsy, she lays her head down in a moment (no second yawn). */
    now.hour = 23;
    play_for(c, &now, 40);
    chr_scenes_play(CHR_SCENE_YAWN);
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 4000));
    chr_scenes_info(&info);
    CHECK(info.drowsy && chr_scenes_sooner() == 6000U);
    CHECK(chr_scenes_farewell(NULL) == 4500U && chr_scenes_playing() == CHR_SCENE_NIGHT && c->direct_gesture != CHR_GESTURE_YAWN);
    /* (The screen's shorter timeout holds while she lays her head down: it would call the farewell off otherwise.) */
    play_for(c, &now, 1000);
    CHECK(chr_scenes_sooner() == 6000U);
    play_for(c, &now, 4600);
    chr_scenes_woken(600000, false, &now);
    chr_scenes_info(&info);
    CHECK(!info.drowsy);
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 6000));
    now.hour = 11;

    /* 认识第 100 天: the first time somebody is there that day, the card with its words; once. */
    now.met_day = now.day - 99;
    press(c, &now);
    CHECK(play_until(c, &now, CHR_SCENE_CARD, 3000) && c->card == 3U);
    play_for(c, &now, 1700);
    CHECK(c->direct_gesture == CHR_GESTURE_CARD && said_is("今天是我们认识的第 100 天。"));
    CHECK(chr_scenes_card_day() == now.day && chr_scenes_card_day() < 0);
    now.card_day = now.day;
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 5000) && c->card == 0U && said_is("谢谢你一直在。"));
    press(c, &now);
    play_for(c, &now, 2000);
    CHECK(chr_scenes_playing() != CHR_SCENE_CARD);
    /* Not on another day; the bench may show it again. */
    now.met_day = now.day - 100;
    now.card_day = -1;
    play_for(c, &now, 2000);
    CHECK(chr_scenes_playing() != CHR_SCENE_CARD);
    now.met_day = now.day - 6;
    chr_scenes_again();
    CHECK(play_until(c, &now, CHR_SCENE_CARD, 3000) && c->card == 1U);
    chr_scenes_play(CHR_SCENE_NONE);
    now.card_day = now.day;
    (void)chr_scenes_card_day();

    /* 第一次说完话: the first talk since she met you ends with a hand at her chest instead of the wave; once. */
    now.first_talk = true;
    now.talk = true;
    play_for(c, &now, 2000);
    now.talk = false;
    play_for(c, &now, 80);
    CHECK(chr_scenes_playing() == CHR_SCENE_FIRST_TALK && c->no_bye && said_is("很高兴认识你。"));
    CHECK(chr_scenes_talked() && !chr_scenes_talked());
    now.first_talk = false;
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 4000));
    now.talk = true;
    play_for(c, &now, 2000);
    now.talk = false;
    play_for(c, &now, 80);
    CHECK(chr_scenes_playing() != CHR_SCENE_FIRST_TALK);

    /* A holiday: a word for it, the first time somebody is there that day; none for 清明节. */
    now.holiday = "中秋节";
    press(c, &now);
    CHECK(play_until(c, &now, CHR_SCENE_FESTIVAL, 3000));
    play_for(c, &now, 400);
    CHECK(said_is("中秋快乐。今晚的月亮一定很圆。"));
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 4000));
    press(c, &now);
    play_for(c, &now, 2000);
    CHECK(chr_scenes_playing() != CHR_SCENE_FESTIVAL);
    now.day += 1;
    now.holiday = "清明节";
    now.card_day = -1;
    press(c, &now);
    play_for(c, &now, 2000);
    CHECK(chr_scenes_playing() != CHR_SCENE_FESTIVAL);
    now.holiday = NULL;

    /* One evening in four she forgets the lamp at dusk: the room goes dark around her, and when somebody comes she
     * sees it ("啊，天都黑了。") and turns it on. */
    bool forgot = false;
    for (int i = 0; i < 40 && !forgot; ++i) {
        now.day += 1;
        now.hour = 17;
        chr_scenes_play(CHR_SCENE_NONE);
        play_for(c, &now, 40);
        now.hour = 18;
        play_for(c, &now, 40);
        chr_scenes_info(&info);
        if (info.lamp_forgot) {
            forgot = true;
            CHECK(!chr_scenes_playing() && chr_room_target().lamp == 0.0f);
            play_for(c, &now, 60000);
            chr_scenes_play(CHR_SCENE_NONE);
            chr_scenes_info(&info);
            CHECK(info.lamp_forgot && chr_room_target().lamp == 0.0f);
            press(c, &now);
            CHECK(play_until(c, &now, CHR_SCENE_LAMP_LATE, 600));
            play_for(c, &now, 900);
            CHECK(said_is("啊，天都黑了。"));
            CHECK(play_until(c, &now, CHR_SCENE_NONE, 6000) && chr_room_target_named() == CHR_LIGHT_EVENING);
        } else {
            CHECK(chr_scenes_playing() == CHR_SCENE_LAMP);
            CHECK(play_until(c, &now, CHR_SCENE_NONE, 7000));
        }
    }
    CHECK(forgot);
    chr_room_close();
    free(c);
}

/* A part of the stage, painted: the window's corner (0..259 x 0..439), and her shelf (840..899 x 200..289). */
enum { WW = 260, WH = 440, SX = 840, SY = 200, SW = 60, SH = 90 };
static void paint_at(uint16_t *pixels, int16_t x0, int16_t y0, int16_t width, int16_t height)
{
    static int16_t line[WW + 4 + 3 * (WW + 1)];
    memset(line, 0, sizeof(line));
    const chr_target_t target = {.pixels = (uint8_t *)pixels, .stride = (uint32_t)width * 2U, .x0 = x0, .y0 = y0,
                                 .x1 = (int16_t)(x0 + width - 1), .y1 = (int16_t)(y0 + height - 1), .scratch = line, .lines = WW};
    (void)chr_room_paint(&target, 0);
}
static void paint_window(uint16_t *pixels) { paint_at(pixels, 0, 0, WW, WH); }

static unsigned differ(const uint16_t *a, const uint16_t *b, unsigned width, unsigned x0, unsigned y0, unsigned x1, unsigned y1)
{
    unsigned n = 0;
    for (unsigned y = y0; y < y1; ++y)
        for (unsigned x = x0; x < x1; ++x) n += a[y * width + x] != b[y * width + x];
    return n;
}

/* The mean colour (0..255 a channel) of a block of a painted part WW wide. */
static void mean_rgb(const uint16_t *pixels, int x0, int y0, int x1, int y1, int out[3])
{
    long sum[3] = {0, 0, 0};
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            const unsigned p = pixels[y * WW + x];
            sum[0] += (long)((p >> 11) << 3);
            sum[1] += (long)(((p >> 5) & 63U) << 2);
            sum[2] += (long)((p & 31U) << 3);
        }
    for (int k = 0; k < 3; ++k) out[k] = (int)(sum[k] / ((long)(x1 - x0) * (y1 - y0)));
}

/* The days her window shows (08 第七节 季节与节日): the season by the month, the moon by its age (round at the Mid-Autumn
 * Festival), snow on a winter night, the tree on her shelf about Christmas, the 福 about the Spring Festival. */
static void test_days(void)
{
    chr_room_days_t days;
    chr_room_calendar(chr_day_of(2026, 4, 10), &days);
    CHECK(days.season == CHR_SPRING && !days.snow && !days.fu && !days.tree && !days.big_moon);
    chr_room_calendar(chr_day_of(2026, 7, 10), &days);
    CHECK(days.season == CHR_SUMMER);
    /* (A full moon on 2026-01-03, a new one on 2026-01-18.) */
    chr_room_calendar(chr_day_of(2026, 1, 3), &days);
    CHECK(days.moon >= 14 && days.moon <= 16);
    chr_room_calendar(chr_day_of(2026, 1, 18), &days);
    CHECK(days.moon <= 1 || days.moon >= 29);
    int32_t autumn = -1, spring = -1;
    for (int32_t day = chr_day_of(2026, 9, 1); day < chr_day_of(2026, 10, 31) && autumn < 0; ++day)
        if (chr_holiday(day) && !strcmp(chr_holiday(day), "中秋节")) autumn = day;
    for (int32_t day = chr_day_of(2027, 1, 15); day < chr_day_of(2027, 2, 28) && spring < 0; ++day)
        if (chr_holiday(day) && !strcmp(chr_holiday(day), "春节")) spring = day;
    CHECK(autumn > 0 && spring > 0);
    chr_room_calendar(autumn, &days);
    CHECK(days.season == CHR_AUTUMN && days.big_moon && days.moon == 15);
    chr_room_calendar(autumn + 1, &days);
    CHECK(!days.big_moon);
    const int32_t eve = chr_day_of(2026, 12, 24);
    chr_room_calendar(eve, &days);
    CHECK(days.season == CHR_WINTER && days.snow && days.tree && !days.fu);
    CHECK(!strcmp(chr_holiday(eve), "平安夜") && !strcmp(chr_holiday(eve + 1), "圣诞节") && !chr_holiday(eve + 2));
    chr_room_calendar(eve + 4, &days);
    CHECK(!days.tree);
    chr_room_calendar(spring - 2, &days);
    CHECK(days.fu);
    chr_room_calendar(spring + 14, &days);
    CHECK(days.fu);
    chr_room_calendar(spring - 3, &days);
    CHECK(!days.fu);
    chr_room_calendar(spring + 15, &days);
    CHECK(!days.fu);
    chr_room_calendar(-1, &days);
    CHECK(days.moon < 0 && !days.snow);

    /* In her room: what is outside her window changes with the season; the 福 and the tree show on their days; at night
     * the moon is up (in its phase) and snow falls in winter, a few small rectangles at a time, inside the window. */
    CHECK(chr_room_carried(1024, 600) && chr_room_has_outside());
    static uint16_t spring_day[WW * WH], autumn_day[WW * WH], winter_day[WW * WH], fu_day[WW * WH], night[WW * WH];
    static uint16_t shelf[SW * SH], tree_shelf[SW * SH];
    chr_room_light_now(&chr_lights[CHR_LIGHT_DAY]);
    chr_room_calendar(chr_day_of(2026, 4, 10), &days);
    chr_room_days(&days);
    paint_window(spring_day);
    chr_room_calendar(chr_day_of(2026, 10, 10), &days);
    chr_room_days(&days);
    paint_window(autumn_day);
    CHECK(differ(spring_day, autumn_day, WW, 11, 69, 188, 411) > 5000U);
    CHECK(differ(spring_day, autumn_day, WW, 0, 0, 8, WH) == 0U);       /* (not her wall) */
    /* By day a house outside is a plain grey, not the autumn's gold (the trees are). The dark red roof far off, by
     * the plant, is outside too (not cut out as a leaf): it changes with the season, as her room does not. */
    int wall[3], trees[3];
    mean_rgb(autumn_day, 158, 338, 166, 346, wall);
    mean_rgb(autumn_day, 60, 300, 95, 325, trees);
    CHECK(wall[0] - wall[2] < 40 && trees[0] - trees[2] > 20);
    CHECK(differ(spring_day, autumn_day, WW, 120, 330, 126, 336) > 30U);
    /* The roofs' edges are the houses' too (the lower roof's slanted end and its top, the upper eave's tip): not one
     * pixel of them the trees' gold by an autumn day. */
    static const int edges[3][4] = {{130, 339, 142, 345}, {142, 332, 148, 337}, {152, 312, 156, 315}};
    unsigned gold = 0;
    for (int e = 0; e < 3; ++e)
        for (int y = edges[e][1]; y < edges[e][3]; ++y)
            for (int x = edges[e][0]; x < edges[e][2]; ++x) {
                const unsigned p = autumn_day[y * WW + x];
                gold += (int)((p >> 11) << 3) - (int)((p & 31U) << 3) > 40;
            }
    if (gold) printf("the roofs' edges: %u pixels gold\n", gold);
    CHECK(gold == 0U);
    chr_room_calendar(spring - 20, &days);
    chr_room_days(&days);
    paint_window(winter_day);
    paint_at(shelf, SX, SY, SW, SH);
    chr_room_calendar(spring, &days);
    chr_room_days(&days);
    paint_window(fu_day);
    CHECK(days.fu && differ(winter_day, fu_day, WW, 122, 239, 168, 285) > 500U && differ(winter_day, fu_day, WW, 0, 0, WW, 235) == 0U &&
          differ(winter_day, fu_day, WW, 0, 239, 115, 305) == 0U);      /* (not under the page's left arrow) */
    chr_room_calendar(chr_day_of(2026, 12, 24), &days);
    chr_room_days(&days);
    paint_at(tree_shelf, SX, SY, SW, SH);
    CHECK(differ(shelf, tree_shelf, SW, 0, 0, SW, SH) > 400U);
    chr_room_calendar(autumn, &days);
    chr_room_days(&days);
    chr_room_light_now(&chr_lights[CHR_LIGHT_LATE]);
    int16_t moon_x = 0, moon_y = 0;
    CHECK(chr_room_moon(&moon_x, &moon_y) && moon_x > 11 && moon_x < 188 && moon_y > 69 && moon_y < 300);
    CHECK(!chr_room_snowing() && chr_room_snow(200, NULL, 0) == 0U);
    chr_rect_t flakes[12];
    CHECK(chr_room_snow(200, flakes, 12) == 0U);
    chr_room_light_now(&chr_lights[CHR_LIGHT_DAY]);
    CHECK(!chr_room_moon(NULL, NULL));
    chr_room_calendar(eve, &days);
    chr_room_days(&days);
    chr_room_light_now(&chr_lights[CHR_LIGHT_LATE]);
    size_t n = chr_room_snow(40, flakes, 12);
    CHECK(n > 0U && n <= 12U && chr_room_snowing());
    for (size_t i = 0; i < n; ++i)
        CHECK(flakes[i].x >= 11 && flakes[i].y >= 69 && flakes[i].x + flakes[i].width <= 188 && flakes[i].y + flakes[i].height <= 411 &&
              flakes[i].width < 40 && flakes[i].height < 40);
    CHECK(chr_room_snow(40, flakes, 12) == 0U);         /* (ten steps a second) */
    CHECK(chr_room_snow(80, flakes, 12) > 0U);
    paint_window(night);
    CHECK(differ(fu_day, night, WW, 11, 69, 188, 411) > 10000U);
    /* The houses outside at night: their windows lit, not the whole corner (a wall there is as bright as the sky). */
    unsigned lit = 0;
    for (unsigned y = 290; y < 408; ++y)
        for (unsigned x = 128; x < 188; ++x) {
            const unsigned p = night[y * WW + x], red = p >> 11, blue = p & 31U;
            lit += red > 18U && red > blue + 8U;
        }
    if (!(lit > 20U && lit < 600U)) printf("lit windows %u\n", lit);
    CHECK(lit > 20U && lit < 600U);
    chr_room_light_now(&chr_lights[CHR_LIGHT_DAY]);
    CHECK(chr_room_snow(200, flakes, 12) == 0U && !chr_room_snowing());
    chr_room_calendar(-1, &days);
    chr_room_days(&days);
    chr_room_close();
}

/* The seldom things and the year's own (08 第七节): writing, she peeks at you (and is caught); dozing over her book; a
 * wish to the moon, and "不告诉你"; she laughs when you answer the tea she held out; the cake a year after you met. */
static void test_seldom(void)
{
    size_t size = 0;
    const void *pack = chr_host_pack(&size);
    chr_t *c = malloc(chr_size());
    CHECK(c && chr_init(c, 1024, 600, 3, pack, size));
    chr_seat(c, 512, 555);
    chr_scene_now_t now = {.hour = 11, .minute = 0, .day = 900, .seen_day = 899, .met_day = 800, .card_day = 900};
    CHECK(chr_room_carried(1024, 600));
    chr_scenes_start(c, &now);
    play_for(c, &now, 61000);
    chr_scenes_play(CHR_SCENE_NONE);
    chr_scenes_info_t info;

    /* 写字时偷看: her eyes come up to you for a moment, and go back down to the page. */
    chr_scenes_peek();
    CHECK(chr_scenes_playing() == CHR_SCENE_WRITE);
    play_for(c, &now, 2700);
    chr_scenes_info(&info);
    CHECK(info.peeking && info.moment == 3U && c->direct_gesture == CHR_GESTURE_PEEK && (c->props & CHR_PROP_NOTE_OPEN));
    play_for(c, &now, 1600);
    chr_scenes_info(&info);
    CHECK(!info.peeking && c->direct_gesture == CHR_GESTURE_WRITE && chr_scenes_playing() == CHR_SCENE_WRITE);
    chr_scenes_play(CHR_SCENE_NONE);
    /* Seen as she peeks (a finger): her eyes go down at once, blushing; she says it was nothing; she does not write on. */
    chr_scenes_peek();
    play_for(c, &now, 2700);
    press(c, &now);
    CHECK(chr_scenes_playing() == CHR_SCENE_PEEK_CAUGHT && c->direct_gesture == CHR_GESTURE_WRITE && said_is("啊……"));
    play_for(c, &now, 1300);
    CHECK(said_is("才、才没有在看你。") || said_is("……没什么。"));
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 3000));
    chr_scenes_info(&info);
    CHECK(info.resume == CHR_SCENE_NONE && (c->props & CHR_PROP_NOTE_SHUT));
    /* A tap on her desk as she peeks: caught first, then what the tap asks. */
    play_for(c, &now, 61000);
    chr_scenes_play(CHR_SCENE_NONE);
    chr_scenes_peek();
    play_for(c, &now, 2700);
    press(c, &now);
    CHECK(chr_scenes_tap(CHR_SPOT_WINDOW) == CHR_TAP_TAKEN && chr_scenes_playing() == CHR_SCENE_PEEK_CAUGHT);
    CHECK(play_until(c, &now, CHR_SCENE_TAP_WINDOW, 4000));
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 4000));

    /* 看书睡着: her eyes grow heavy over her book, she nods off; touched, she wakes as one touched. */
    now.hour = 20;
    play_for(c, &now, 40);
    chr_scenes_play(CHR_SCENE_DOZE_BOOK);
    play_for(c, &now, 1000);
    CHECK(c->direct_gesture == CHR_GESTURE_READ && c->direct_eyes == CHR_EYES_FREE);
    bool asleep = false;
    for (uint32_t t = 0; t < 60000U && !asleep; t += 40U) {
        play_for(c, &now, 40);
        asleep = c->direct_gesture == CHR_GESTURE_SLEEP;
    }
    CHECK(asleep && chr_scenes_playing() == CHR_SCENE_DOZE_BOOK);
    press(c, &now);
    CHECK(chr_scenes_playing() == CHR_SCENE_WAKE_TOUCH);
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 8000));
    /* Left alone, she sleeps a while, wakes by herself ("啊……不小心睡着了。") and smiles. */
    chr_scenes_play(CHR_SCENE_DOZE_BOOK);
    bool woke = false;
    for (uint32_t t = 0; t < 110000U && !woke; t += 40U) {
        play_for(c, &now, 40);
        woke = said_is("啊……不小心睡着了。");
    }
    CHECK(woke && c->direct_eyes == CHR_EYES_OPEN);
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 4000));
    /* Somebody while she still reads: she looks up from her book, as when reading. */
    play_for(c, &now, 61000);
    chr_scenes_play(CHR_SCENE_DOZE_BOOK);
    play_for(c, &now, 1000);
    press(c, &now);
    CHECK(c->direct_gesture == CHR_GESTURE_READ && c->direct_eyes == CHR_EYES_BRIGHT);
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 1000));

    /* 对月许愿: at night with the moon in her window, now and then (one time in four at the Mid-Autumn Festival); once a
     * night; somebody soon after: "不告诉你". */
    now.hour = 21;
    now.moon = now.big_moon = true;
    play_for(c, &now, 40);
    bool wished = false;
    for (int i = 0; i < 80 && !wished; ++i) {
        chr_scenes_next();
        play_for(c, &now, 40);
        wished = chr_scenes_playing() == CHR_SCENE_WISH;
        if (!wished) chr_scenes_play(CHR_SCENE_NONE);
    }
    CHECK(wished);
    play_for(c, &now, 3200);
    CHECK(c->direct_gesture == CHR_GESTURE_WISH);
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 6000));
    for (int i = 0; i < 80; ++i) {
        chr_scenes_next();
        play_for(c, &now, 40);
        CHECK(chr_scenes_playing() != CHR_SCENE_WISH);
        chr_scenes_play(CHR_SCENE_NONE);
    }
    chr_scenes_play(CHR_SCENE_WISH);
    play_for(c, &now, 3500);
    press(c, &now);
    CHECK(play_until(c, &now, CHR_SCENE_WISH_SECRET, 1000));
    play_for(c, &now, 400);
    CHECK(said_is("刚才许了个愿……不告诉你。"));
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 4000));
    press(c, &now);
    play_for(c, &now, 1000);
    CHECK(chr_scenes_playing() != CHR_SCENE_WISH_SECRET);

    /* 点窗 at night: what is out there (snow; the Mid-Autumn moon). */
    now.snow = true;
    play_for(c, &now, 40);
    CHECK(chr_scenes_tap(CHR_SPOT_WINDOW) == CHR_TAP_TAKEN);
    play_for(c, &now, 200);
    CHECK(said_is("下雪了。") || said_is("外面下雪了，好安静。"));
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 4000));
    now.snow = false;
    play_for(c, &now, 61000);
    chr_scenes_play(CHR_SCENE_NONE);
    CHECK(chr_scenes_tap(CHR_SPOT_WINDOW) == CHR_TAP_TAKEN);
    play_for(c, &now, 200);
    CHECK(said_is("今晚的月亮好圆啊。"));
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 4000));
    now.moon = now.big_moon = false;

    /* 递茶以后你接话: she holds her (hot) tea out to you, you speak, and she laughs; a talk long after: no laugh. */
    /* (Tea to the last drop, and a fresh pot: hot.) */
    for (int i = 0; i < 4; ++i) {
        chr_scenes_info(&info);
        if (info.cup && info.hot_ms > 60000U) break;
        chr_scenes_play(CHR_SCENE_TEA);
        CHECK(play_until(c, &now, CHR_SCENE_NONE, 20000));
    }
    chr_scenes_info(&info);
    CHECK(info.cup && info.hot_ms > 60000U);
    CHECK(chr_scenes_tap(CHR_SPOT_CUP) == CHR_TAP_TAKEN);
    play_for(c, &now, 1000);
    CHECK(c->direct_gesture == CHR_GESTURE_TEA_OFFER);
    now.talk = true;
    play_for(c, &now, 40);
    CHECK(chr_scenes_playing() == CHR_SCENE_LAUGH);
    play_for(c, &now, 1000);
    CHECK(c->direct_eyes == CHR_EYES_SMILE && chr_scenes_playing() == CHR_SCENE_LAUGH);
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 3000));
    now.talk = false;
    play_for(c, &now, 2000);
    now.talk = true;
    play_for(c, &now, 200);
    CHECK(chr_scenes_playing() != CHR_SCENE_LAUGH);
    now.talk = false;
    play_for(c, &now, 2000);
    chr_scenes_play(CHR_SCENE_NONE);

    /* 认识满一年: the first time somebody is there that day, a cake on her desk (instead of the card), its candle lit;
     * the cake stays that day, the candle burns out after ten minutes; the next day it is gone. */
    now.hour = 11;
    now.met_day = now.day - 364;
    now.card_day = -1;
    play_for(c, &now, 40);
    press(c, &now);
    CHECK(play_until(c, &now, CHR_SCENE_CAKE, 3000) && (c->props & CHR_PROP_CAKE) && c->candle && c->card == 0U);
    play_for(c, &now, 1700);
    CHECK(said_is("我们认识一整年了。"));
    CHECK(chr_scenes_card_day() == now.day);
    now.card_day = now.day;
    CHECK(play_until(c, &now, CHR_SCENE_NONE, 8000) && said_is("谢谢你一直在。"));
    chr_scenes_info(&info);
    CHECK(info.cake && info.candle && (c->props & CHR_PROP_CAKE));
    chr_rect_t box;
    CHECK(chr_prop_box(c, CHR_PROP_CAKE, &box) && box.y > 400 && c->fig.wick_y < 0);
    chr_scenes_pass(10 * 60000);
    play_for(c, &now, 40);
    chr_scenes_info(&info);
    CHECK(info.cake && !info.candle && !c->candle && (c->props & CHR_PROP_CAKE));
    now.day += 1;
    play_for(c, &now, 40);
    chr_scenes_info(&info);
    CHECK(!info.cake && !(c->props & CHR_PROP_CAKE));
    press(c, &now);
    play_for(c, &now, 2000);
    CHECK(chr_scenes_playing() != CHR_SCENE_CAKE && chr_scenes_playing() != CHR_SCENE_CARD);
    chr_room_close();
    free(c);
}

int main(void)
{
    test_sentences();
    test_last_words();
    test_scenes();
    test_own_time();
    test_events();
    test_days();
    test_seldom();
    /* Every subscribed name is told apart from the others, and the list ends. */
    size_t count = 0;
    while (chr_director_event(count)) ++count;
    CHECK(count >= 14);
    for (size_t i = 0; i < count; ++i)
        for (size_t k = i + 1; k < count; ++k) CHECK(strcmp(chr_director_event(i), chr_director_event(k)) != 0);
    CHECK(!strcmp(chr_director_event(0), XIAOTAI_EVENT_STARTED));

    chr_director_set(~0U, false);
    (void)waiting(0);
    chr_director_handle(XIAOTAI_EVENT_STARTED, 0, "");
    CHECK(queued(CHR_CUE_GREET));

    /* Network: down is offline and a shiver, online again cheers, the service going away is connecting again. */
    chr_director_set(CHR_CONNECTING, true);
    chr_director_handle("platform.online", 0, "");
    CHECK(chr_director_conditions() == 0 && waiting(0) == 0);
    chr_director_handle("net.down", 0, "");
    CHECK(chr_director_conditions() == CHR_OFFLINE && queued(CHR_CUE_SHIVER));
    chr_director_handle("net.down", 0, "");
    CHECK(!queued(CHR_CUE_SHIVER));
    chr_director_set(CHR_OFFLINE, false);
    chr_director_set(CHR_CONNECTING, true);
    chr_director_handle("platform.online", 0, "");
    CHECK(chr_director_conditions() == 0 && queued(CHR_CUE_CHEER));
    chr_director_handle("platform.online", 0, "");
    CHECK(!queued(CHR_CUE_CHEER));
    chr_director_handle("platform.offline", 0, "");
    CHECK(chr_director_conditions() == CHR_CONNECTING);
    chr_director_set(~0U, false);

    /* A talk is connected and runs; the service is done with it, whose last words are still heard; then it is over. */
    chr_director_handle("ai_talk.state", CHR_DIRECTOR_TALK_CONNECTING, "");
    CHECK(chr_director_conditions() == CHR_STARTING);
    chr_director_handle("ai_talk.state", 4, "");
    CHECK(chr_director_conditions() == 0);
    chr_director_handle("ai_talk.state", CHR_DIRECTOR_TALK_ENDING, "");
    CHECK(chr_director_conditions() == CHR_PARTING);
    chr_director_handle("ai_talk.state", 0, "");
    CHECK(chr_director_conditions() == 0 && waiting(0) == 0);

    /* A call rings, connects and ends, and is not waved at (she was not there); an alarm rings and stops. */
    chr_director_handle("call.incoming", 0, "peer");
    CHECK(chr_director_conditions() == CHR_RINGING);
    chr_director_handle("call.connected", 0, "");
    CHECK(chr_director_conditions() == CHR_IN_CALL);
    chr_director_handle("call.ended", 0, "");
    CHECK(chr_director_conditions() == 0 && waiting(0) == 0);
    chr_director_handle("call.incoming", 0, "peer");
    chr_director_handle("call.ended", 0, "missed");
    CHECK(chr_director_conditions() == 0 && waiting(0) == 0);
    chr_director_handle("alarm.ringing", 1, "wake up");
    CHECK(chr_director_conditions() == CHR_ALARM);
    chr_director_handle("alarm.ringing", 0, "wake up");
    CHECK(chr_director_conditions() == 0 && queued(CHR_CUE_NOD));

    /* The volume announced at start is not a reaction; a change is, with its value. */
    chr_director_handle("settings.changed", 50, "audio.volume");
    CHECK(!queued(CHR_CUE_VOLUME));
    chr_director_handle("settings.changed", 80, "audio.volume");
    int32_t value = 0;
    CHECK(chr_director_take_cues(&value, clock_ms()) == bit(CHR_CUE_VOLUME) && value == 80);
    chr_director_handle("settings.changed", 80, "audio.volume");
    CHECK(!queued(CHR_CUE_VOLUME));
    chr_director_handle("settings.changed", 1, "audio.mic_muted");
    CHECK(chr_director_conditions() == CHR_MUTED);
    chr_director_handle("settings.changed", 0, "audio.mic_muted");
    CHECK(chr_director_conditions() == 0);
    chr_director_handle("settings.changed", 3, "screen.sleep");
    CHECK(waiting(0) == 0);
    chr_director_handle("input.rejected", 0, "talk.start");
    CHECK(queued(CHR_CUE_ERROR));
    chr_director_handle("media.output_error", 0, "volume");
    CHECK(queued(CHR_CUE_ERROR));

    /* The bench: a cue by number, and no mood held unless it asked. */
    chr_director_cue(CHR_CUE_VOLUME, 30);
    CHECK(chr_director_take_cues(&value, clock_ms()) == bit(CHR_CUE_VOLUME) && value == 30);
    chr_director_cue(CHR_CUE_COUNT, 0);
    CHECK(waiting(0) == 0);
    uint32_t packed = 0;
    CHECK(!chr_director_shown(1000, &packed));
    test_waiting();
    test_device();

    if (failures) {
        fprintf(stderr, "FAIL: theme_character_director: %d checks failed\n", failures);
        return EXIT_FAILURE;
    }
    printf("PASS: theme_character_director\n");
    return EXIT_SUCCESS;
}
