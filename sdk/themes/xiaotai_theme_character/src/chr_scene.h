// SPDX-License-Identifier: MIT
#pragma once
/* Her day in her room: scenes of a few beats each (the first meeting, falling asleep, being woken) that direct her
 * (chr_direct()), light the room (chr_room_light()), set what is on her desk and give the caption words of her own.
 * Between scenes the room is lit for the time of day, and drifts to the next light in small steps while she keeps
 * still. Left alone, she has time of her own: after a while she takes up something the hour has for her (a book,
 * her notebook, a cup of tea, the window), for a while, and puts it down again, and so on (chr_scenes_step()). Some
 * things happen once: the lamp at dusk, good night, your coming back after half an hour or after days. The actor
 * (chr_actor.c) says what happens (the time, a talk, a touch, the screen going dark and coming back); the scenes say
 * how she takes it. The timing of each beat is the event loop's (08-事件循环.md, event_mock.py, tea_mock.py).
 *
 * One instance, on the UI task. Without a room the scenes still direct her and only the light is left out. */
#include <stdbool.h>
#include <stdint.h>
#include "chr.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CHR_SCENE_NONE = 0,
    CHR_SCENE_MEET,          /* 初见: the first time she is on the screen of a bound device */
    CHR_SCENE_DOZE,          /* 入睡: the screen is about to go dark */
    CHR_SCENE_NIGHT,         /* 深夜没人时入睡: the same, late at night */
    CHR_SCENE_WAKE_TOUCH,    /* 起床 A: woken by a touch, in the day */
    CHR_SCENE_WAKE_MORNING,  /* 起床 B: the first time in a morning */
    CHR_SCENE_WAKE_LATE,     /* 起床 C: late at night; sleepy for the talk that follows */
    CHR_SCENE_WAKE_WORD,     /* 起床 D: by the wake word, straight to listening */
    /* Her own time (08 第五、六节): what she takes up when nobody is with her. */
    CHR_SCENE_READ,          /* 看书 */
    CHR_SCENE_WRITE,         /* 写本子 */
    CHR_SCENE_CHIN,          /* 托腮发呆 */
    CHR_SCENE_WINDOW,        /* 看窗外 */
    CHR_SCENE_TUCK,          /* 理头发 */
    CHR_SCENE_TEA,           /* 喝茶 (07 一杯茶的时间) */
    CHR_SCENE_YAWN,          /* 深夜打个哈欠 */
    /* Once in a while. */
    CHR_SCENE_BACK,          /* 你回来了: somebody after half an hour alone */
    CHR_SCENE_AWAY,          /* 很久不见: somebody after days */
    CHR_SCENE_LAMP,          /* 天黑开灯 */
    CHR_SCENE_GOODNIGHT,     /* 道晚安: after a talk late in the evening that said good night; then she sleeps */
    CHR_SCENE_BEDTIME,       /* 入睡 after good night: the lamp is out already */
    /* Things on her desk you tap (08 第六节): what she does, once; a glance the second time; nothing after that. */
    CHR_SCENE_TAP_CUP,       /* 点茶杯: she holds her cup out to you (an empty one she only looks at) */
    CHR_SCENE_TAP_NOTE,      /* 点本子: she hugs her notebook to her chest; it stays shut for a while */
    CHR_SCENE_TAP_LAMP,      /* 点台灯: it goes off and on again (or on and off), she looks at it, then at you */
    CHR_SCENE_TAP_WINDOW,    /* 点窗: she looks out, and says what she sees at that time of day */
    /* Days to remember. */
    CHR_SCENE_CARD,          /* 认识第 7、30、100、365 天: a little card held up, the words on it drawn */
    CHR_SCENE_FIRST_TALK,    /* 第一次说完话: a hand at her chest, a small heart */
    CHR_SCENE_FESTIVAL,      /* a holiday: a word for it, the first time somebody comes that day */
    /* How one thing hands over to the next (08 第七节). */
    CHR_SCENE_LAMP_LATE,     /* she forgot the lamp at dusk, and sees it is dark when somebody comes */
    CHR_SCENE_STRETCH,       /* after a long read: rubs her eyes, stretches */
    CHR_SCENE_GOODNIGHT_SOFT,/* 道晚安 with a hand at her chest */
    /* Small things while she sits and waits (08 第七节 小动作). */
    CHR_SCENE_BLINK,         /* two slow blinks */
    CHR_SCENE_TILT,          /* her head to one side, and back */
    CHR_SCENE_HUM,           /* she hums: a little note */
    /* Seldom (08 第七节 少见的时刻), and what comes of them; the year's own days. */
    CHR_SCENE_DOZE_BOOK,     /* 看书睡着: her eyes grow heavy over her book, she nods off on her arms, and wakes */
    CHR_SCENE_WISH,          /* 对月许愿: at night, the moon in her window: her palms together, her eyes shut */
    CHR_SCENE_WISH_SECRET,   /* somebody comes soon after her wish: "不告诉你" */
    CHR_SCENE_PEEK_CAUGHT,   /* writing, she peeked at you and you saw it: her eyes go down to the page, blushing */
    CHR_SCENE_LAUGH,         /* you answered the tea she held out to you (a talk began): she laughs */
    CHR_SCENE_CAKE,          /* a year since you met: a little cake on her desk, its candle lit, instead of a card */
    CHR_SCENE_COUNT
} chr_scene_t;
extern const char *const chr_scene_names[CHR_SCENE_COUNT];
chr_scene_t chr_scene_find(const char *name);       /* NONE for an unknown name */

/* The time of day as her room shows it: 6-10 morning, 10-17 day, 17-18 dusk (the room as painted), 18-23 evening,
 * 23-6 late. UNKNOWN until the clock is set. */
typedef enum { CHR_TIME_UNKNOWN = 0, CHR_TIME_MORNING, CHR_TIME_DAY, CHR_TIME_DUSK, CHR_TIME_EVENING, CHR_TIME_LATE } chr_time_t;
chr_time_t chr_time_of(int hour);
/* Late at night, as a wake goes (23-5): she wakes sleepy. */
bool chr_time_late(int hour);

/* What the actor knows this step. */
typedef struct {
    int16_t hour, minute;    /* < 0: the clock is not set */
    int32_t day;             /* days since 1970, local; < 0 unknown */
    bool talk;               /* a talk runs, or is being connected */
    bool touched;            /* she took a touch for herself (stroked, held) */
    bool pressed;            /* a finger came down on the page: somebody is there */
    bool goodnight;          /* the words of this talk, or the last, said good night (晚安) */
    int32_t seen_day;        /* the last day somebody was with her, as stored; < 0: never, or not read yet */
    int32_t met_day;         /* the day she met you, as stored; <= 0: never, or not read yet */
    int32_t card_day;        /* the last day she held up a card, as stored; < 0: never (or not read yet: -2) */
    bool first_talk;         /* she has met you and no talk has ended since (as stored): the next is the first */
    const char *holiday;     /* today's holiday as the clock page names it (chr_holiday()); NULL none */
    /* What her window shows of the day (chr_room_days()): the season (chr_season_t); the moon is in it; the Mid-Autumn
     * Festival's; snow falls outside. */
    uint8_t season;
    bool moon, big_moon, snow;
} chr_scene_now_t;

/* [ui] On the page, before the first step: she sits at (x, y), and the room is lit for `now` at once. */
void chr_scenes_start(chr_t *c, const chr_scene_now_t *now);
/* [ui] Plays a scene from its start (NONE ends the one that plays). */
void chr_scenes_play(chr_scene_t scene);
chr_scene_t chr_scenes_playing(void);
/* [ui] Before her step. True when a scene ended in this step (it was played out or cut short by a talk). */
bool chr_scenes_step(uint32_t dt_ms, const chr_scene_now_t *now);
/* [ui] Whether the first meeting has been played out to its end since chr_scenes_start(); true once. */
bool chr_scenes_met(void);

/* [ui] The screen is about to go dark: she falls asleep. Returns how long that takes, in ms, and in *fade_ms how
 * much of its end the backlight takes to fade. Before she is asleep she asks for the pictures of her waking. */
uint32_t chr_scenes_farewell(uint32_t *fade_ms);
/* [ui] It does not go dark after all (somebody came). */
void chr_scenes_stay(void);
/* [ui] The screen has come on again after a sleep of `slept_ms`: she wakes as the time and the wake word say. */
void chr_scenes_woken(uint32_t slept_ms, bool by_word, const chr_scene_now_t *now);

/* [ui] Once each, for the actor to store: the day she held up a card (< 0: none since the last call); whether the first
 * talk's moment (CHR_SCENE_FIRST_TALK) was played. */
int32_t chr_scenes_card_day(void);
bool chr_scenes_talked(void);
/* Bench: the card of today, and the first talk's moment, may come again. */
void chr_scenes_again(void);

/* Things in her room a finger may tap (the actor finds which, chr_scenes_spot_at()), and what she does about a tap. */
typedef enum { CHR_SPOT_NONE = 0, CHR_SPOT_CUP, CHR_SPOT_NOTE, CHR_SPOT_LAMP, CHR_SPOT_WINDOW, CHR_SPOTS } chr_spot_t;
typedef enum {
    CHR_TAP_IGNORED = 0,     /* the third time on the same thing, and on: nothing (the touch is to be dropped) */
    CHR_TAP_GLANCE,          /* only her eyes go to it (the second time; or she is busy with something else) */
    CHR_TAP_TAKEN,           /* she does something about it (now, or as soon as she has put down what she holds) */
} chr_tap_t;
extern const char *const chr_spot_names[CHR_SPOTS];
/* [ui] The thing in her room at (x, y) of the stage: the cup and the notebook as they show on her desk, the lamp, the
 * window; NONE elsewhere, and without a room. */
chr_spot_t chr_scenes_spot_at(int16_t x, int16_t y);
/* [ui] A tap on it (a finger came down and went up there, briefly, on nothing else of the page). */
chr_tap_t chr_scenes_tap(chr_spot_t spot);

/* [ui] The day somebody was last with her (a talk, a finger on the page, the screen woken), for the actor to store:
 * < 0 nobody since chr_scenes_start(). */
int32_t chr_scenes_seen_day(void);
/* [ui] Time she was not on the screen (behind a dialog, the screen dark) and so not stepped: it is hers as well (the
 * tea cools in it, it counts towards half an hour alone). */
void chr_scenes_pass(uint32_t ms);
/* [ui] For the bench: her own time begins now (the wait before it is over); as if nobody had been with her for so many
 * minutes. */
void chr_scenes_next(void);
/* For the bench: she writes, and peeks at you 2.5 s in (写字时偷看). */
void chr_scenes_peek(void);
void chr_scenes_quiet(uint32_t minutes);
/* [ui] For the bench: as if nobody had been with her since the start (with a stored day long ago: "很久不见" next). */
void chr_scenes_unseen(void);

/* [ui] Her own words for the caption and the hint under them; NULL for none. Static strings. */
void chr_scenes_lines(const char **words, const char **hint);
/* [ui] A sleep timeout of her own, shorter than the one set: one minute after a talk late at night, a moment after
 * good night. 0: none. */
uint32_t chr_scenes_sooner(void);

/* For the bench: how long the last scene waited for pictures, in all and at most per beat. */
typedef struct {
    uint8_t scene, beat;
    int16_t hour;            /* hers (the clock's, or the bench's), < 0 not known */
    bool night_talk, talk;   /* woken late at night (chr_scenes_sooner()); a talk at her last step */
    uint32_t played, cut, waited_ms, wait_max_ms;
    /* Her own time: how long she has been left alone, and how long before she takes something up; the two she took up
     * last (scenes); today's cups of tea and lamp; what is left in her cup (0 empty .. 2) and how long it stays hot. */
    int32_t day, seen_day;   /* today; the last day somebody was with her this run (< 0 none) */
    uint32_t idle_ms, wait_ms, quiet_ms, hot_ms;
    uint8_t recent[2], teas, cup;
    bool lamp_lit, bedtime;
    /* The joins and small things: how many times somebody came today; the last thing tapped and how often in a row;
     * what follows the last thing she did (a scene), or what a talk cut short that she goes back to; the notebook
     * stays shut for so long; she forgot the lamp tonight; she is drowsy (late at night, she sleeps soon). */
    uint8_t visits, tap_spot, taps, follow, resume;
    uint32_t note_shut_ms;
    bool lamp_forgot, drowsy;
    /* The moment of the scene that plays (a smile, a heart drawn, a peek); she peeks at you now; the year's cake is on
     * her desk, its candle lit. */
    uint8_t moment;
    bool peeking, cake, candle;
} chr_scenes_info_t;
void chr_scenes_info(chr_scenes_info_t *out);

#ifdef __cplusplus
}
#endif
