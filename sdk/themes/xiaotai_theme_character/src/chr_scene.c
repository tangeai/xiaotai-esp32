// SPDX-License-Identifier: MIT
/* Her scenes (chr_scene.h). A scene is a row of beats: each says how long it lasts, which picture of her shows (the
 * base one, her sitting, unless it names a gesture), her eyes and blush, how the room's light goes over it, and the
 * words of her own the caption shows. The next beat's picture is asked for while a beat shows, and a beat whose
 * successor has not come yet waits for it a little (a change of picture is never a wait in the middle of a move).
 *
 * The lengths are the event loop's (08-事件循环.md; the mock, event_mock.py, is the reference for the rhythm). */
#include "chr_scene.h"

#include <string.h>
#include "chr_internal.h"
#include "chr_room.h"
#include "chr_sprites.h"

/* What a beat does as it begins, or while it lasts. */
enum {
    B_CREASE = 1u << 0,         /* her sleeve's mark on her cheek, from now on (it fades over CREASE_MS) */
    B_DING = 1u << 1,           /* the lamp comes on: a ring round it */
    B_WAKE = 1u << 2,           /* she is asleep: the pictures of her waking are asked for */
    B_LINGER = 1u << 3,         /* its words stay after the scene, until somebody answers */
    B_HOLD = 1u << 4,           /* it lasts as long as the scene says, a time picked from its range */
    B_PAGES = 1u << 5,          /* she turns a page of her book now and then */
    B_CUP = 1u << 6,            /* the cup is in her hands, not on the desk */
    B_NOTE = 1u << 7,           /* her notebook lies open */
    B_STEAM = 1u << 8,          /* the tea in her hands steams (while it is hot) */
    B_BLOW = 1u << 9,           /* she blows on it: the steam bends away; only while the tea is hot */
    B_CLINK = 1u << 10,         /* the cup is set down on its saucer: a small glint */
    B_SOMETIMES = 1u << 11,     /* played three times in ten */
    B_SAY = 1u << 12,           /* its words are the scene's, picked as it begins (one of a few, not the last one) */
    B_FLICK = 1u << 13,         /* the lamp goes off if it is on (on if off); the second time, back as it was */
    B_HUG = 1u << 14,           /* her notebook is in her arms, not on the desk */
    B_HEART = 1u << 15,         /* a small heart rises beside her */
    B_HUM = 1u << 16,           /* she hums: a little note rises */
    B_AMUSED = 1u << 17,        /* reading: one book in four, a smile comes into her eyes for a moment, and she reads on */
    B_DOODLE = 1u << 18,        /* writing: one time in eight, a little heart is drawn on the page; one in four, her eyes
                                 * come up to you for a moment (写字时偷看) */
};
enum { CREASE_MS = 20000, LINGER_MS = 20000, WAIT_MOST_MS = 800, MEET_CUT_MS = 600 };
/* Between scenes the room drifts to the light of the time of day: 25 steps over a minute, while she keeps still. */
enum { DRIFT_STEPS = 25, DRIFT_STEP_MS = 2400, FIRST_STEPS = 6, FIRST_STEP_MS = 150 };
/* The minute after a talk late at night, and then she sleeps; the moment after good night. */
enum { NIGHT_AWAKE_MS = 60000, BEDTIME_MS = 1000 };
/* Her own time (08 第五节): she takes something up 20-40 s after she was left alone (twice that late at night), and puts
 * it down within 0.4 s when somebody comes (each beat of putting it down is cut to its share of that). A page every
 * 15 s or so. Three cups of tea a day at most; a cup holds two, and is hot for ten minutes after it is made. Half an
 * hour alone, and somebody's coming is "你回来了"; three days, "很久不见". */
enum { WAIT_MIN_MS = 20000, WAIT_MAX_MS = 40000, HURRY_MS = 400, PAGE_MS = 15000, TEAS = 3, CUP_FULL = 2,
       HOT_MS = 600000, BACK_MS = 30 * 60000, AWAY_DAYS = 3, AWAY_START_MS = 120000 };
/* The joins (08 第七节): her eyes go to you first, for this long, before her head (where the picture lets her eyes be
 * drawn over it); what a talk or a tap cut short she takes up again after it, if it was no longer ago than this, a
 * moment after; what often follows a thing comes after a short wait. A thing on her desk tapped again within a minute
 * is the same tapping; her notebook, hugged, stays shut for five minutes. Small things while she waits, one time in
 * three. Late at night, drowsy, she sleeps after a moment; dozing over her book, 30-60 s. A card is held up only for
 * somebody who was there in the last ten minutes. */
enum { EYES_FIRST_MS = 150, RESUME_MS = 120000, RESUME_WAIT_MS = 1500, FOLLOW_MIN_MS = 3000, FOLLOW_MAX_MS = 6000,
       TAP_AGAIN_MS = 60000, NOTE_SHUT_MS = 5 * 60000, DROWSY_MS = 6000, CARD_SEEN_MS = 10 * 60000, AMUSED_MS = 2000,
       TEA_MEMORY_MS = 20 * 60000 };
/* The seldom things (08 第七节 少见的时刻: one time in fifty that she takes something up; a wish to the moon one time in
 * four at the Mid-Autumn Festival), once a night each; how long she peeks at you as she writes; a talk this soon after
 * she held out her tea is your answer to it; somebody this soon after her wish asks about it; the candle on the year's
 * cake burns this long. */
enum { SELDOM = 50, WISH_FESTIVAL = 4, PEEK_MS = 1500, OFFER_MS = 15000, WISH_SEEN_MS = 60000, CANDLE_MS = 10 * 60000 };

typedef struct {
    uint16_t ms;
    uint8_t gesture, eyes;      /* chr_gesture_t (NONE: she sits); chr_eyes_t */
    uint8_t blush;              /* hundredths; 0: her own */
    uint8_t steps;              /* the light goes to `light` in this many steps over the beat */
    uint32_t flags;
    const chr_light_t *from;    /* the light at once, as the beat begins */
    const chr_light_t *light;
    const char *words, *hint;
} beat_t;

#define G(name) CHR_GESTURE_##name
#define E(name) CHR_EYES_##name
#define LIGHT(name) (&chr_lights[CHR_LIGHT_##name])

/* The lights of the scenes that are none of the room's own. */
static const chr_light_t up_a_third = {.bulbs = 1.0f, .upto = 0.3f}, up_two_thirds = {.bulbs = 1.0f, .upto = 0.65f},
                         up_all = {.bulbs = 1.0f, .upto = 1.0f};
static const chr_light_t dawn_0 = {.bulbs = 0.6f, .upto = 1.0f}, dawn_1 = {.bulbs = 0.4f, .upto = 1.0f, .day = 0.35f},
                         dawn_2 = {.bulbs = 0.3f, .upto = 1.0f, .day = 0.55f}, dawn_3 = {.bulbs = 0.2f, .upto = 1.0f, .day = 0.75f},
                         dawn_4 = {.upto = 1.0f, .day = 0.85f};
static const chr_light_t night_0 = {.bulbs = 0.5f, .upto = 1.0f}, night_dim = {.lamp = 0.12f, .bulbs = 0.3f, .upto = 1.0f};

/* 初见: the room is dark and she has her eyes shut; the string of lights comes on along the shelf, then the lamp; she
 * opens her eyes, sees you, puts her hair behind her ear, bows, introduces herself and asks your name. */
static const beat_t meet[] = {
    {.ms = 1500, .eyes = E(SHUT), .from = LIGHT(DARK)},
    {.ms = 500, .eyes = E(SHUT), .steps = 1, .light = &up_a_third},
    {.ms = 500, .eyes = E(SHUT), .steps = 1, .light = &up_two_thirds},
    {.ms = 500, .eyes = E(SHUT), .steps = 1, .light = &up_all},
    {.ms = 500, .eyes = E(SHUT), .steps = 1, .flags = B_DING, .light = LIGHT(EVENING)},
    {.ms = 400, .eyes = E(SHUT)},
    {.ms = 400, .eyes = E(HALF)},
    {.ms = 400, .eyes = E(OPEN)},
    {.ms = 800, .eyes = E(BRIGHT), .blush = 35},
    {.ms = 1200, .gesture = G(TUCK), .blush = 30},
    {.ms = 2000, .gesture = G(BOW), .blush = 20, .words = "初次见面。"},
    {.ms = 2500, .gesture = G(HEART), .blush = 15, .words = "我是小钛。以后，请多指教。"},
    {.ms = 2500, .gesture = G(TILT), .flags = B_LINGER, .words = "该怎么称呼你呢？", .hint = "叫我的名字，或者点我"},
};
/* A talk before she has bowed: she says who she is, quickly, and listens. */
enum { MEET_BOW = 10, MEET_INTRO = 11 };

/* 入睡 (six seconds; the backlight fades over the last three): her eyes grow heavy, she lays her head on her arms. */
static const beat_t doze[] = {
    {.ms = 2000, .eyes = E(HALF)},
    {.ms = 2500, .gesture = G(SLEEP), .flags = B_WAKE},
    {.ms = 1500, .gesture = G(SLEEP)},
};
/* 深夜没人时入睡: a yawn, heavy eyes, and asleep as the lamp goes low. */
static const beat_t night[] = {
    {.ms = 1500, .gesture = G(YAWN)},
    {.ms = 2000, .eyes = E(HALF)},
    {.ms = 2500, .gesture = G(SLEEP), .steps = 5, .flags = B_WAKE, .light = &night_dim},
};
/* 起床 A: touched in the day she looks up, rubs her eyes, sees you looking and smooths her fringe, then sits up. */
static const beat_t wake_touch[] = {
    {.ms = 1000, .gesture = G(SLEEP)},
    {.ms = 1200, .gesture = G(RUB), .flags = B_CREASE},
    {.ms = 1400, .gesture = G(CAUGHT), .blush = 30, .words = "啊……被你看到了。"},
    {.ms = 2000, .eyes = E(SMILE), .blush = 12, .flags = B_SAY},
};
/* 起床 B: the first time in a morning, as the day comes in at the window and the string of lights goes out. */
static const beat_t wake_morning[] = {
    {.ms = 1400, .gesture = G(SLEEP), .steps = 3, .from = &dawn_0, .light = &dawn_1},
    {.ms = 1200, .gesture = G(RUB), .steps = 2, .flags = B_CREASE, .light = &dawn_2},
    {.ms = 1300, .gesture = G(YAWN), .steps = 2, .light = &dawn_3},
    {.ms = 1300, .gesture = G(STRETCH), .steps = 3, .light = &dawn_4},
    {.ms = 2200, .eyes = E(SMILE), .steps = 1, .flags = B_SAY, .light = LIGHT(MORNING)},
};
/* 起床 C: late at night the lamp comes on low; she rubs her eyes and stays half asleep. */
static const beat_t wake_late[] = {
    {.ms = 900, .gesture = G(SLEEP), .from = &night_0},
    {.ms = 700, .gesture = G(SLEEP), .steps = 1, .light = LIGHT(LATE)},
    {.ms = 1400, .gesture = G(RUB), .eyes = E(HALF), .flags = B_CREASE},
    {.ms = 2200, .eyes = E(HALF), .words = "这么晚了……还没睡吗？"},
};
/* 起床 D: called by the wake word she only looks up, and listens (half a second in all). */
static const beat_t wake_word[] = {
    {.ms = 250, .gesture = G(SLEEP), .flags = B_CREASE},
    {.ms = 250, .eyes = E(OPEN)},
};

/* Her own time. 看书: eyes on the book, a page now and then; at the end, or when somebody comes, she looks up from it
 * (the book goes away as she sits up). */
static const beat_t reading[] = {
    {.gesture = G(READ), .flags = B_HOLD | B_PAGES | B_AMUSED},
    {.ms = EYES_FIRST_MS, .gesture = G(READ), .eyes = E(BRIGHT)},     /* (her eyes come up first, then her head) */
    {.ms = 300, .gesture = G(READ_UP)},
};
/* 写本子: she writes, stops to think (a finger at her chin), writes on; the notebook is shut as she sits up. */
static const beat_t writing[] = {
    {.gesture = G(WRITE), .flags = B_HOLD | B_NOTE | B_DOODLE},
    {.ms = 2000, .gesture = G(THINK), .flags = B_NOTE},
    {.gesture = G(WRITE), .flags = B_HOLD | B_NOTE},
    {.ms = 300},
};
/* 托腮发呆, 看窗外, 理头发; and late at night a yawn, with heavy eyes after it. */
static const beat_t chin[] = {{.gesture = G(CHIN), .flags = B_HOLD}};
static const beat_t window[] = {{.gesture = G(WINDOW), .flags = B_HOLD}};
static const beat_t tuck[] = {{.ms = 3000, .gesture = G(TUCK)}};
static const beat_t yawn[] = {{.ms = 1500, .gesture = G(YAWN)}, {.ms = 1200, .eyes = E(HALF)}};
/* 喝茶 (07 一杯茶的时间, tea_mock.py): she lifts the cup from the desk (held low for a moment on the way), looks at the
 * tea, blows on it while it is hot, sips, breathes out, looks out of the window with it, sometimes holds it out to you;
 * then it goes back down to its saucer on the desk. */
static const beat_t tea[] = {
    {.ms = 160, .gesture = G(TEA_LOW), .flags = B_CUP | B_STEAM},
    {.ms = 2640, .gesture = G(TEA_LIFT), .flags = B_CUP | B_STEAM},
    {.ms = 1500, .gesture = G(TEA_BLOW), .flags = B_CUP | B_STEAM | B_BLOW},
    {.ms = 1500, .gesture = G(TEA_SIP), .flags = B_CUP},
    {.ms = 3000, .gesture = G(TEA_RELAX), .flags = B_CUP | B_STEAM},
    {.ms = 2500, .gesture = G(TEA_WINDOW), .flags = B_CUP | B_STEAM},
    {.ms = 2500, .gesture = G(TEA_OFFER), .flags = B_CUP | B_STEAM | B_SOMETIMES | B_SAY},
    {.ms = 240, .gesture = G(TEA_LIFT), .flags = B_CUP | B_STEAM},
    {.ms = 160, .gesture = G(TEA_LOW), .flags = B_CUP | B_STEAM},
    {.ms = 800, .flags = B_CLINK},
};
enum { TEA_SIP_BEAT = 3, TEA_DOWN = 7 };

/* 你回来了: her eyes come up to you, and the smile comes into them. */
static const beat_t back[] = {
    {.ms = 300, .eyes = E(BRIGHT)},
    {.ms = 1500, .eyes = E(SMILE), .blush = 15, .flags = B_SAY},
};
/* 很久不见: she sees you and is still for a moment; then her eyes smile, a hand goes to her chest, and she asks. */
static const beat_t away[] = {
    {.ms = 600, .eyes = E(BRIGHT)},
    {.ms = 1200, .eyes = E(SMILE), .blush = 30},
    {.ms = 2000, .gesture = G(HEART), .blush = 30, .words = "你回来了。"},
    {.ms = 2000, .gesture = G(TILT), .blush = 20, .flags = B_LINGER, .words = "最近还好吗？"},
};
/* 天黑开灯: she looks out as the day goes and the room darkens with it, turns to the lamp, it comes on, and she turns
 * back with a little smile as the string of lights comes on too. */
static const chr_light_t dusk_dark = {.upto = 1.0f, .ambient = 0.25f}, dusk_lamp = {.lamp = 1.0f, .upto = 1.0f, .ambient = 0.25f};
static const beat_t lamp[] = {
    {.ms = 3000, .gesture = G(WINDOW), .steps = 4, .light = &dusk_dark},
    {.ms = 800, .gesture = G(LAMP)},
    {.ms = 600, .gesture = G(LAMP), .flags = B_DING, .from = &dusk_lamp},
    {.ms = 1500, .eyes = E(SMILE), .steps = 2, .light = LIGHT(EVENING)},
};
/* 道晚安: a sleepy wave, she looks to the lamp and it goes out (the string of lights stays); then she sleeps (bedtime,
 * the screen's own farewell). */
static const chr_light_t bulbs_only = {.bulbs = 1.0f, .upto = 1.0f}, bulbs_low = {.bulbs = 0.3f, .upto = 1.0f};
static const beat_t goodnight[] = {
    {.ms = 1500, .gesture = G(WAVE), .eyes = E(HALF), .flags = B_SAY},
    {.ms = 800, .gesture = G(LAMP)},
    {.ms = 700, .gesture = G(LAMP), .from = &bulbs_only},
};
static const beat_t bedtime[] = {
    {.ms = 1500, .gesture = G(SLEEP), .flags = B_WAKE},
    {.ms = 1500, .gesture = G(SLEEP), .steps = 3, .light = &bulbs_low},
};
/* 道晚安, softly: a hand at her chest as she says it; the lamp goes out as with the wave. */
static const beat_t goodnight_soft[] = {
    {.ms = 1800, .gesture = G(HEART), .eyes = E(HALF), .blush = 10, .flags = B_SAY},
    {.ms = 800, .gesture = G(LAMP)},
    {.ms = 700, .gesture = G(LAMP), .from = &bulbs_only},
};

/* Things on her desk you tap (08 第六节). 点茶杯: she lifts her cup and holds it out to you a little, and it goes back
 * to its saucer; over a cup gone cold (no steam) she only smiles (the last beat; the others are left out then). */
static const beat_t tap_cup[] = {
    {.ms = 160, .gesture = G(TEA_LOW), .flags = B_CUP | B_STEAM},
    {.ms = 500, .gesture = G(TEA_LIFT), .flags = B_CUP | B_STEAM},
    {.ms = 2500, .gesture = G(TEA_OFFER), .flags = B_CUP | B_STEAM | B_SAY},
    {.ms = 240, .gesture = G(TEA_LIFT), .flags = B_CUP | B_STEAM},
    {.ms = 160, .gesture = G(TEA_LOW), .flags = B_CUP | B_STEAM},
    {.ms = 800, .eyes = E(SMILE), .flags = B_CLINK},
    {.ms = 2000, .eyes = E(SMILE), .blush = 10, .flags = B_SAY},
};
enum { TAP_CUP_EMPTY = 6 };
/* 点本子: she snatches up her notebook and hugs it to her chest, blushing; it goes back on the desk shut, and stays
 * shut for a while (NOTE_SHUT_MS). */
static const beat_t tap_note[] = {
    {.ms = 250, .gesture = G(HUG), .blush = 45, .flags = B_HUG},
    {.ms = 2200, .gesture = G(HUG), .blush = 45, .flags = B_HUG | B_SAY},
    {.ms = 400, .blush = 25},
};
/* 点台灯: it goes off and on again (on and off, when it was off); she turns to it, then back to you with a smile that
 * scolds a little. */
static const beat_t tap_lamp[] = {
    {.ms = 300, .flags = B_FLICK},
    {.ms = 300, .flags = B_FLICK},
    {.ms = 1000, .gesture = G(LAMP)},
    {.ms = 1800, .eyes = E(SMILE), .blush = 15, .flags = B_SAY},
};
/* 点窗: she looks out, and says what she sees at that time of day. */
static const beat_t tap_window[] = {
    {.ms = 2800, .gesture = G(WINDOW), .flags = B_SAY},
    {.ms = 300},
};

/* 认识第 N 天: a little card held up to you, with the words on it; she smiles over it; then a hand at her chest. */
static const beat_t card[] = {
    {.ms = 1500, .gesture = G(CARD), .blush = 35},
    {.ms = 2000, .gesture = G(CARD), .eyes = E(SMILE), .blush = 25, .flags = B_SAY},
    {.ms = 2000, .gesture = G(HEART), .eyes = E(SMILE), .blush = 20, .flags = B_LINGER, .words = "谢谢你一直在。"},
};
/* 第一次说完话 (once): a hand at her chest, her eyes smiling, a small heart. */
static const beat_t first_talk[] = {
    {.ms = 3000, .gesture = G(HEART), .eyes = E(SMILE), .blush = 25, .flags = B_HEART, .words = "很高兴认识你。"},
};
/* A holiday, the first time somebody is there that day: a word for it. */
static const beat_t festival[] = {
    {.ms = 300, .eyes = E(BRIGHT)},
    {.ms = 2500, .eyes = E(SMILE), .blush = 15, .flags = B_SAY},
};
/* 忘了开灯 (one evening in four): the room went dark at dusk around her; somebody comes, and she sees it. */
static const beat_t lamp_late[] = {
    {.ms = 500, .eyes = E(BRIGHT)},
    {.ms = 1500, .eyes = E(OPEN), .words = "啊，天都黑了。"},
    {.ms = 800, .gesture = G(LAMP)},
    {.ms = 600, .gesture = G(LAMP), .flags = B_DING, .from = &dusk_lamp},
    {.ms = 1500, .eyes = E(SMILE), .steps = 2, .light = LIGHT(EVENING)},
};
/* After a long read: she rubs her eyes and stretches. */
static const beat_t stretch[] = {
    {.ms = 1200, .gesture = G(RUB)},
    {.ms = 1500, .gesture = G(STRETCH)},
    {.ms = 800, .eyes = E(SMILE)},
};
/* 看书睡着 (seldom, of an evening): she reads; her eyes grow heavy and close, and she nods off on her arms (the book gone
 * down); after a while she wakes with a start, rubs her eyes (her sleeve's mark on her cheek) and smiles at herself.
 * Somebody who comes while she still reads is looked up at as from her book (the last two beats, else left out);
 * asleep, she wakes as one touched (or called, to a talk). */
static const beat_t doze_book[] = {
    {.gesture = G(READ), .flags = B_HOLD | B_PAGES},
    {.ms = 2500, .gesture = G(READ), .eyes = E(HALF)},
    {.ms = 2000, .gesture = G(READ), .eyes = E(SHUT)},
    {.gesture = G(SLEEP), .flags = B_HOLD | B_WAKE},
    {.ms = 1200, .gesture = G(RUB), .flags = B_CREASE},
    {.ms = 1800, .eyes = E(OPEN), .blush = 25, .words = "啊……不小心睡着了。"},
    {.ms = 1500, .eyes = E(SMILE), .blush = 15},
    {.ms = EYES_FIRST_MS, .gesture = G(READ), .eyes = E(BRIGHT)},
    {.ms = 300, .gesture = G(READ_UP)},
};
enum { DOZE_ASLEEP = 3, DOZE_UP = 7 };
/* 对月许愿 (seldom, at night with the moon in her window): she looks out at it, puts her palms together and shuts her
 * eyes, then smiles to herself. */
static const beat_t wish[] = {
    {.ms = 3000, .gesture = G(WINDOW)},
    {.ms = 4000, .gesture = G(WISH), .blush = 15},
    {.ms = 1500, .eyes = E(SMILE), .blush = 20},
};
enum { WISH_MADE = 1 };
/* Somebody soon after her wish: she blushes, and keeps it to herself. */
static const beat_t wish_secret[] = {
    {.ms = 300, .eyes = E(BRIGHT), .blush = 30},
    {.ms = 2600, .gesture = G(HEART), .eyes = E(SMILE), .blush = 35, .flags = B_LINGER, .words = "刚才许了个愿……不告诉你。"},
};
/* 写字时偷看, seen: her eyes go down to her page at once, and she blushes; then she sits up, the notebook shut. */
static const beat_t peek_caught[] = {
    {.ms = 1200, .gesture = G(WRITE), .blush = 50, .flags = B_NOTE, .words = "啊……"},
    {.ms = 1800, .gesture = G(WRITE), .blush = 40, .flags = B_NOTE | B_SAY},
    {.ms = 300, .blush = 25},
};
/* 递茶以后你接话: she laughs, a little shy, as the talk begins. */
static const beat_t laugh[] = {
    {.ms = 250, .eyes = E(BRIGHT), .blush = 20},
    {.ms = 1800, .eyes = E(SMILE), .blush = 28},
};
/* 认识满一年: a little cake on her desk, its candle lit (instead of the card); she smiles over it, then a hand at her
 * chest and a small heart. The cake stays on her desk all that day, its candle lit for a while (CANDLE_MS). */
static const beat_t cake[] = {
    {.ms = 1500, .eyes = E(BRIGHT), .blush = 35},
    {.ms = 2500, .eyes = E(SMILE), .blush = 30, .flags = B_SAY},
    {.ms = 2500, .gesture = G(HEART), .eyes = E(SMILE), .blush = 25, .flags = B_HEART | B_LINGER, .words = "谢谢你一直在。"},
};

/* Small things while she waits (08 第七节 小动作): two slow blinks; her head to one side and back; she hums. */
static const beat_t blink[] = {
    {.ms = 300, .eyes = E(SHUT)}, {.ms = 400, .eyes = E(OPEN)}, {.ms = 300, .eyes = E(SHUT)}, {.ms = 500, .eyes = E(OPEN)},
};
static const beat_t tilt[] = {{.ms = 1600, .gesture = G(TILT)}, {.ms = 300}};
static const beat_t hum[] = {{.ms = 2400, .eyes = E(SMILE), .flags = B_HUM}};

typedef struct {
    const beat_t *beats;
    uint8_t count;
    bool through_talk;          /* a talk does not cut it short: it is the talk's own beginning */
    bool own;                   /* her own time: she puts it down when somebody comes */
    uint8_t down;               /* the first beat of putting it down (0: there is nothing to put down) */
    uint8_t hold_min, hold_max; /* seconds, for a B_HOLD beat */
    bool small;                 /* a small thing while she waits: not one of what she took up, and the wait goes on */
} scene_t;
#define BEATS(list) .beats = list, .count = (uint8_t)(sizeof(list) / sizeof(list[0]))
static const scene_t scenes[CHR_SCENE_COUNT] = {
    [CHR_SCENE_MEET] = {BEATS(meet)},
    [CHR_SCENE_DOZE] = {BEATS(doze)},
    [CHR_SCENE_NIGHT] = {BEATS(night)},
    [CHR_SCENE_WAKE_TOUCH] = {BEATS(wake_touch)},
    [CHR_SCENE_WAKE_MORNING] = {BEATS(wake_morning)},
    [CHR_SCENE_WAKE_LATE] = {BEATS(wake_late)},
    [CHR_SCENE_WAKE_WORD] = {BEATS(wake_word), .through_talk = true},
    [CHR_SCENE_READ] = {BEATS(reading), .own = true, .down = 1, .hold_min = 40, .hold_max = 120},
    [CHR_SCENE_WRITE] = {BEATS(writing), .own = true, .down = 3, .hold_min = 14, .hold_max = 44},
    [CHR_SCENE_CHIN] = {BEATS(chin), .own = true, .hold_min = 15, .hold_max = 30},
    [CHR_SCENE_WINDOW] = {BEATS(window), .own = true, .hold_min = 10, .hold_max = 20},
    [CHR_SCENE_TUCK] = {BEATS(tuck), .own = true},
    [CHR_SCENE_TEA] = {BEATS(tea), .own = true, .down = TEA_DOWN},
    [CHR_SCENE_YAWN] = {BEATS(yawn), .own = true},
    [CHR_SCENE_BACK] = {BEATS(back)},
    [CHR_SCENE_AWAY] = {BEATS(away)},
    [CHR_SCENE_LAMP] = {BEATS(lamp)},
    [CHR_SCENE_GOODNIGHT] = {BEATS(goodnight)},
    [CHR_SCENE_BEDTIME] = {BEATS(bedtime)},
    [CHR_SCENE_TAP_CUP] = {BEATS(tap_cup)},
    [CHR_SCENE_TAP_NOTE] = {BEATS(tap_note)},
    [CHR_SCENE_TAP_LAMP] = {BEATS(tap_lamp)},
    [CHR_SCENE_TAP_WINDOW] = {BEATS(tap_window)},
    [CHR_SCENE_CARD] = {BEATS(card)},
    [CHR_SCENE_FIRST_TALK] = {BEATS(first_talk)},
    [CHR_SCENE_FESTIVAL] = {BEATS(festival)},
    [CHR_SCENE_LAMP_LATE] = {BEATS(lamp_late)},
    [CHR_SCENE_STRETCH] = {BEATS(stretch), .own = true},
    [CHR_SCENE_GOODNIGHT_SOFT] = {BEATS(goodnight_soft)},
    [CHR_SCENE_BLINK] = {BEATS(blink), .own = true, .small = true},
    [CHR_SCENE_TILT] = {BEATS(tilt), .own = true, .small = true},
    [CHR_SCENE_HUM] = {BEATS(hum), .own = true, .small = true},
    [CHR_SCENE_DOZE_BOOK] = {BEATS(doze_book), .own = true, .down = DOZE_UP, .hold_min = 20, .hold_max = 45},
    [CHR_SCENE_WISH] = {BEATS(wish), .own = true, .down = 2},
    [CHR_SCENE_WISH_SECRET] = {BEATS(wish_secret)},
    [CHR_SCENE_PEEK_CAUGHT] = {BEATS(peek_caught)},
    [CHR_SCENE_LAUGH] = {BEATS(laugh), .through_talk = true},
    [CHR_SCENE_CAKE] = {BEATS(cake)},
};

const char *const chr_scene_names[CHR_SCENE_COUNT] = {
    "none", "meet", "doze", "night", "wake_touch", "wake_morning", "wake_late", "wake_word",
    "read", "write", "chin", "window", "tuck", "tea", "yawn", "back", "away", "lamp", "goodnight", "bedtime",
    "tap_cup", "tap_note", "tap_lamp", "tap_window", "card", "first_talk", "festival", "lamp_late", "stretch",
    "goodnight_soft", "blink", "tilt", "hum", "doze_book", "wish", "wish_secret", "peek_caught", "laugh", "cake",
};
const char *const chr_spot_names[CHR_SPOTS] = {"none", "cup", "note", "lamp", "window"};

/* What she takes up in each part of the day (08 第五节): 6-10, 10-15, 15-17 (afternoon tea first, once), at dusk only
 * the window, 18-23, late at night; while the clock is not set, the day's. */
#define S(name) CHR_SCENE_##name
static const uint8_t morning_own[] = {S(READ), S(WINDOW), S(TUCK)}, day_own[] = {S(READ), S(WRITE), S(WINDOW)},
                     afternoon_own[] = {S(READ), S(CHIN)}, dusk_own[] = {S(WINDOW)},
                     evening_own[] = {S(READ), S(WRITE), S(CHIN), S(TEA)}, late_own[] = {S(WRITE), S(CHIN), S(YAWN)};

chr_scene_t chr_scene_find(const char *name)
{
    for (unsigned i = 1; name && i < CHR_SCENE_COUNT; ++i)
        if (!strcmp(name, chr_scene_names[i])) return (chr_scene_t)i;
    return CHR_SCENE_NONE;
}

chr_time_t chr_time_of(int hour)
{
    if (hour < 0 || hour > 23) return CHR_TIME_UNKNOWN;
    if (hour >= 6 && hour < 10) return CHR_TIME_MORNING;
    if (hour >= 10 && hour < 17) return CHR_TIME_DAY;
    if (hour == 17) return CHR_TIME_DUSK;
    if (hour >= 18 && hour < 23) return CHR_TIME_EVENING;
    return CHR_TIME_LATE;
}

bool chr_time_late(int hour) { return hour >= 23 || (hour >= 0 && hour < 5); }

static bool lamp_forgotten(void);

static const chr_light_t *light_of(chr_time_t time)
{
    switch (time) {
    case CHR_TIME_MORNING: return LIGHT(MORNING);
    case CHR_TIME_DAY:
    case CHR_TIME_DUSK: return LIGHT(DAY);     /* at dusk the lamp comes on with a scene of its own (lamp[]) */
    case CHR_TIME_EVENING: return lamp_forgotten() ? &dusk_dark : LIGHT(EVENING);   /* (or she forgot it) */
    case CHR_TIME_LATE: return lamp_forgotten() ? &dusk_dark : LIGHT(LATE);
    default: return LIGHT(PAINTED);    /* a clock that is not set: the room as it was painted */
    }
}

enum { TIME_NONE = 0xFF };

/* Her day, which a new page does not begin again: the first morning and the lamp of a day, her cups of tea, what she
 * took up last, the time she has been on the screen and when somebody was last with her. */
static struct {
    int32_t morning_day;            /* the day she last woke to a morning */
    int32_t lamp_day, tea_day, afternoon_tea_day;
    uint8_t teas, cup, recent[2];
    uint32_t hot_ms, rng;
    double clock_ms, last_ms;       /* her time on the screen; when somebody was last there */
    int32_t seen_day;               /* the day of that, as far as it is known (< 0 nobody since the start) */
    bool met, came;                 /* came: somebody was there since the start (perhaps before the day was known) */
    /* The days to remember: the card held up today (and to be stored), the first talk's moment played (to be stored),
     * the holiday said, the lamp forgotten at dusk, a little heart drawn in her notebook. */
    int32_t card_day, card_out, festival_day, forgot_day, doodle_day;
    bool first_played, talked_out;
    /* Comings in a day; the thing on her desk tapped last, how often in a row and when; till when her notebook stays
     * shut; when she last had tea (what she remembers of it); what a talk or a tap cut short, and when. */
    int32_t visit_day;
    uint8_t visits, tap_spot, taps, resume;
    double tap_ms, note_shut_ms, tea_ms, resume_ms;
    /* The seldom things of a night (the day they were last); when she last held out her tea, made a wish; the day of
     * the year's cake, and till when its candle burns. */
    int32_t doze_day, wish_day, cake_day;
    double offer_ms, wish_ms, candle_ms;
    /* The line each scene said last (+ 1), not said again next time; the last small thing; the last good night soft. */
    uint8_t said[CHR_SCENE_COUNT], small_last;
    bool soft_last;
} d = {.morning_day = -1, .lamp_day = -1, .tea_day = -1, .afternoon_tea_day = -1, .seen_day = -1, .card_day = -1,
       .card_out = -1, .festival_day = -1, .forgot_day = -1, .doodle_day = -1, .visit_day = -1, .doze_day = -1,
       .wish_day = -1, .cake_day = -1};

static struct {
    chr_t *c;
    uint8_t scene, beat, then;      /* then: a scene to play when this one is over */
    float beat_ms, wait_ms, length_ms, page_ms;
    float hurry_ms;                 /* putting it down quickly: the most each beat of that may last */
    uint32_t skip;                  /* the beats of this scene that are not played this time */
    uint8_t lit;                    /* the time of day whose light the room is at or going to; TIME_NONE: a scene's */
    bool lit_blind;                 /* that light was chosen before the clock was known */
    int16_t hour;
    int32_t day;
    bool cut, night_talk, talk_was;
    bool hurry;                     /* she is putting down what she holds, quickly: somebody came */
    bool drank;                     /* this cup of tea was sipped */
    bool asleep;                    /* a scene of falling asleep was played out: she sleeps until woken */
    bool bedtime;                   /* she said good night: she sleeps now */
    bool fresh;                     /* this page has not yet seen whether you were away long */
    float idle_ms, own_wait_ms;     /* alone since; and how long before she takes something up */
    const char *words, *hint;
    float linger_ms;
    /* What comes after this scene, its words kept (a tap while she says hello); what may follow what she did last; the
     * small thing of this wait is decided; a talk ended that was the first (its moment once her last words are
     * heard), and said good night. What she was at when somebody came. The wait before she takes up again what was
     * cut short. Late at night, drowsy after a yawn. */
    uint8_t queued, follow, was;
    bool filled, first_due, first_night, drowsy, dark_seen;
    float resume_wait_ms;
    /* A moment within a beat (a smile over her book, a heart drawn), at and until; done. The lamp flicked: as it was. */
    uint8_t moment;
    float moment_at, moment_end;
    bool moment_done, flicked;
    chr_light_t flick_saved;
    /* What she knows of the days: the day she met you (as stored), and the card's day count (0: none); what her window
     * shows (chr_scene_now_t). She is peeking at you (a moment of writing); the cake on her desk, as last set. */
    int32_t met_day;
    uint16_t card_n;
    const char *holiday;
    uint8_t season;
    bool moon, big_moon, snow;
    bool peeking, cake_set, candle;
    chr_scenes_info_t info;
} s;
enum { MOMENT_NONE = 0, MOMENT_AMUSED, MOMENT_DOODLE, MOMENT_PEEK };

static bool lamp_forgotten(void) { return d.forgot_day >= 0 && d.forgot_day == s.day; }

static uint32_t rnd(void)
{
    uint32_t x = d.rng ? d.rng : 0x9E3779B9U;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return d.rng = x;
}

static float between(float low, float high) { return low + (high - low) * (float)(rnd() >> 8) * (1.0f / 16777216.0f); }

static void words(const char *said, const char *hint)
{
    s.words = said;
    s.hint = hint;
}

static void ding(void);

/* One of a few lines, not the one this scene said last time. */
static const char *one_of(const char *const *lines, unsigned count)
{
    unsigned i = count > 1U ? rnd() % count : 0U;
    if (count > 1U && d.said[s.scene] == i + 1U) i = (i + 1U) % count;
    d.said[s.scene] = (uint8_t)(i + 1U);
    return lines[i];
}
#define ONE_OF(...) one_of((const char *const[]){__VA_ARGS__}, sizeof((const char *const[]){__VA_ARGS__}) / sizeof(const char *))

static bool late(void) { return s.hour >= 0 && chr_time_late(s.hour); }
/* The night an hour belongs to: after midnight, the day before's. */
static int32_t night_of(void) { return s.hour >= 0 && s.hour < 6 && s.day > 0 ? s.day - 1 : s.day; }
/* The pack has a picture of this gesture. */
static bool has_picture(uint8_t gesture)
{
    return chr_pack_slot(&s.c->pack, chr_pose_slot(gesture)) != CHR_NO_SPRITE;
}

/* 你回来了, as it is now (08 第七节): late at night; the third time today and on, the second; the tea she had a while
 * ago; what she was at when you came; or one of a few. */
static const char *back_line(void)
{
    if (late()) return "这么晚才回来呀。";
    if (d.visits >= 3U) return "今天好黏人呀。";
    if (d.visits == 2U) return "又来啦？";
    if (d.tea_ms > 0.0 && d.clock_ms - d.tea_ms < (double)TEA_MEMORY_MS && rnd() % 2U) return "刚泡了茶，可惜你喝不到。";
    if (s.was == CHR_SCENE_READ) return "回来啦。";
    if (s.was == CHR_SCENE_WINDOW) return "你来啦。";
    return ONE_OF("回来啦。", "你来啦。", "欢迎回来。");
}

/* The word for a holiday (as the clock page names it); none for a day not to be wished well (清明节), or not known. */
static const char *holiday_line(const char *name)
{
    static const struct { const char *name, *line; } days[] = {
        {"春节", "新年快乐！今年也请多指教。"}, {"除夕", "今天是除夕呢，要和家人好好吃顿饭哦。"}, {"元旦", "新年快乐！"},
        {"元宵节", "元宵节快乐，记得吃汤圆哦。"}, {"劳动节", "劳动节快乐，今天好好休息吧。"}, {"端午节", "端午安康。"},
        {"儿童节", "儿童节快乐！今天也可以当个小孩子哦。"}, {"七夕", "今天是七夕……要陪我看星星吗？"},
        {"教师节", "今天是教师节呢。"}, {"中秋节", "中秋快乐。今晚的月亮一定很圆。"}, {"国庆节", "国庆快乐！"},
        {"重阳节", "重阳节了，记得给家里打个电话哦。"}, {"腊八节", "腊八节，要喝一碗热热的腊八粥哦。"},
        {"平安夜", "今天是平安夜呢，要平平安安的哦。"}, {"圣诞节", "圣诞快乐！"},
    };
    for (size_t i = 0; name && i < sizeof(days) / sizeof(days[0]); ++i)
        if (!strcmp(name, days[i].name)) return days[i].line;
    return NULL;
}

static bool hot(void);

/* A word on the season, by day at the window (as its colours show it). */
static const char *season_line(void)
{
    switch (s.season) {
    case CHR_SPRING: return "春天的风好舒服。";
    case CHR_SUMMER: return "夏天的太阳好亮。";
    case CHR_AUTUMN: return "秋天了，天好高。";
    default: return "外面好冷，还是屋里暖和。";
    }
}

/* The words of a beat that has its scene's (B_SAY), as things are now. */
static const char *line(void)
{
    const bool dreamt = rnd() % 5U == 0U;     /* waking, one time in five */
    switch (s.scene) {
    case CHR_SCENE_BACK: return back_line();
    case CHR_SCENE_WAKE_TOUCH: return dreamt ? "做了个好梦。" : ONE_OF("你来啦。", "嗯……你来啦。");
    case CHR_SCENE_WAKE_MORNING:
        return dreamt ? "做了个好梦。早上好。" : ONE_OF("早上好。今天也一起加油吧。", "早安。睡得好吗？", "早上好呀。");
    case CHR_SCENE_TEA: return ONE_OF("要不要也来一杯？", "这茶很香哦。", "给你也倒一杯？");
    case CHR_SCENE_TAP_CUP:
        return hot() ? ONE_OF("要不要也来一杯？", "给你也倒一杯？", "这茶很香哦。") : ONE_OF("茶凉了，待会儿再泡一壶。", "这杯已经凉了……");
    case CHR_SCENE_TAP_NOTE:
        return d.doodle_day == s.day && s.day >= 0 ? "刚才画的……不许看！" : ONE_OF("不许偷看！", "这个……不可以看。", "是秘密哦。");
    case CHR_SCENE_TAP_LAMP: return ONE_OF("别闹。", "别闹啦。", "好啦，别玩灯了。");
    case CHR_SCENE_TAP_WINDOW:
        /* At night what is out there: snow, the Mid-Autumn moon, the moon, or none; by day now and then the season. */
        switch (chr_time_of(s.hour)) {
        case CHR_TIME_DUSK: return ONE_OF("天要黑了。", "晚霞好漂亮。");
        case CHR_TIME_EVENING:
        case CHR_TIME_LATE:
            if (s.snow) return ONE_OF("下雪了。", "外面下雪了，好安静。");
            if (s.big_moon) return "今晚的月亮好圆啊。";
            if (s.moon) return ONE_OF("月亮出来了。", "今晚的月亮真好看。");
            return ONE_OF("外面好安静。", "今晚看不到月亮呢。");
        default:
            if (s.hour >= 0 && rnd() % 2U) return season_line();
            return chr_time_of(s.hour) == CHR_TIME_MORNING ? ONE_OF("今天天气真好。", "早上的太阳好暖和。")
                                                           : ONE_OF("今天天气真好。", "云走得好慢。");
        }
    case CHR_SCENE_CARD:
        switch (s.card_n) {
        case 7: return "今天是我们认识的第 7 天。";
        case 30: return "今天是我们认识的第 30 天。";
        case 100: return "今天是我们认识的第 100 天。";
        case 365: return "我们认识一整年了。";
        default: return "谢谢你一直陪着我。";
        }
    case CHR_SCENE_FESTIVAL: return s.holiday ? holiday_line(s.holiday) : NULL;
    case CHR_SCENE_PEEK_CAUGHT: return ONE_OF("才、才没有在看你。", "……没什么。");
    case CHR_SCENE_CAKE: return "我们认识一整年了。";
    case CHR_SCENE_GOODNIGHT:
    case CHR_SCENE_GOODNIGHT_SOFT:
        if (s.hour >= 0 && s.hour < 5) return "要早点睡哦。晚安。";
        return s.scene == CHR_SCENE_GOODNIGHT ? ONE_OF("晚安，明天见。", "晚安，做个好梦。") : ONE_OF("晚安。", "晚安……明天也要来哦。");
    default: return NULL;
    }
}

/* A small heart beside her chest (the first talk); a note over her head (she hums); a heart on the page she writes. */
static void rise(chr_fx_t kind, float x, float y, float size)
{
    chr_t *c = s.c;
    if (!chr_fx_drawn(c, kind) && !chr_fx_drawn(c, kind == FX_NOTE ? FX_NOTE2 : FX_HEART)) return;
    chr_particle_t *q = chr_spark(c, kind, x, y, 0.0f, 1800.0f, size);
    q->vy = -38.0f;
    q->sway = 6.0f;
    q->fade_in = 200.0f;
    q->fade_out = 600.0f;
}

static void doodle(void)
{
    chr_rect_t box;
    if (!chr_prop_box(s.c, CHR_PROP_NOTE_OPEN, &box)) return;
    rise(FX_HEART_SMALL, (float)box.x + (float)box.width * 0.5f - s.c->anchor_x, (float)box.y + 16.0f - s.c->anchor_y, 0.6f);
    d.doodle_day = s.day;
}

/* The lamp, tapped: off if it is on (on if off), and back as it was the second time; a ring round it as it comes on. */
static void flick(void)
{
    if (!s.flicked) {
        s.flick_saved = chr_room_target();
        static const chr_light_t bulbs = {.bulbs = 1.0f, .upto = 1.0f};
        chr_light_t other = s.flick_saved;
        if (other.painted) other = bulbs;
        else other.lamp = other.lamp > 0.05f ? 0.0f : 1.0f;
        chr_room_light_now(&other);
        if (other.lamp > 0.05f) ding();
        s.flicked = true;
    } else {
        chr_room_light_now(&s.flick_saved);
        if (s.flick_saved.lamp > 0.05f && !s.flick_saved.painted) ding();
        s.flicked = false;
    }
}

/* A ring round the lamp as it comes on (where the room has it: tools/character/room.py). */
static void ding(void)
{
    if (!s.c) return;
    chr_t *c = s.c;
    if (!chr_fx_drawn(c, FX_RING_GOLD) && !chr_fx_drawn(c, FX_RING_SKY)) return;
    chr_particle_t *q = chr_spark(c, chr_fx_drawn(c, FX_RING_GOLD) ? FX_RING_GOLD : FX_RING_SKY, 930.0f - c->anchor_x,
                                  440.0f - c->anchor_y, 0.0f, 400.0f, 1.2f);
    q->fade_in = 40.0f;
}

/* The small glint of the cup set down on its saucer. */
static void clink(void)
{
    chr_t *c = s.c;
    if ((!c->fig.cups[0][0] && !c->fig.cups[0][1]) || !chr_fx_drawn(c, FX_SPARK)) return;
    chr_particle_t *q = chr_spark(c, FX_SPARK, (float)c->fig.cups[0][0] + 20.0f, (float)c->fig.cups[0][1] + 6.0f, 0.0f, 500.0f, 0.5f);
    if (q) q->fade_in = 40.0f;
}

static bool hot(void) { return d.cup && d.hot_ms; }
/* The year's cake is on her desk all that day; its candle burns a while. */
static bool cake_today(void) { return s.day >= 0 && d.cake_day == s.day; }

/* What stands on her desk and whether her tea steams, as the beat has it (and between scenes: the cup and the shut
 * notebook; steam while the tea is hot). */
static void desk(const beat_t *b)
{
    const uint32_t flags = b ? b->flags : 0U;
    s.cake_set = cake_today();
    chr_props(s.c, (flags & B_CUP ? 0U : CHR_PROP_CUP) |
                   (flags & B_HUG ? 0U : flags & B_NOTE ? CHR_PROP_NOTE_OPEN : CHR_PROP_NOTE_SHUT) |
                   (s.cake_set ? CHR_PROP_CAKE : 0U));
    s.candle = s.cake_set && d.clock_ms < d.candle_ms;
    chr_candle(s.c, s.candle);
    const bool steams = hot() && (flags & B_CUP ? (flags & B_STEAM) != 0 : true);
    chr_steam(s.c, steams ? 1.0f : 0.0f, flags & B_BLOW ? 1.0f : 0.0f);
}

/* The pictures of her waking as it will be at this hour (chr_scenes_woken()), asked for before she sleeps. */
static void fetch_waking(void)
{
    static const uint8_t late[] = {G(RUB)}, morning[] = {G(RUB), G(YAWN), G(STRETCH)}, day[] = {G(RUB), G(CAUGHT)};
    if (chr_time_late(s.hour)) (void)chr_fetch(s.c, late, 1);
    else if (s.hour >= 5 && s.hour < 10 && s.day != d.morning_day) (void)chr_fetch(s.c, morning, 3);
    else (void)chr_fetch(s.c, day, 2);
}

/* The beat after `index` that is played this time; the scene's count when there is none. */
static unsigned after(unsigned index)
{
    const unsigned count = scenes[s.scene].count;
    while (++index < count && (s.skip >> index & 1U)) {}
    return index;
}

static void begin(unsigned index)
{
    const scene_t *scene = &scenes[s.scene];
    const beat_t *b = &scene->beats[index];
    s.beat = (uint8_t)index;
    s.beat_ms = 0.0f;
    s.wait_ms = 0.0f;
    s.page_ms = 0.0f;
    s.length_ms = b->flags & B_HOLD ? between((float)scene->hold_min, (float)scene->hold_max) * 1000.0f : (float)b->ms;
    if (s.hurry && s.length_ms > s.hurry_ms) s.length_ms = s.hurry_ms;
    s.peeking = false;
    if (b->gesture == G(TEA_OFFER)) d.offer_ms = d.clock_ms;
    if (s.scene == CHR_SCENE_WISH && index == WISH_MADE) d.wish_ms = d.clock_ms;
    chr_direct(s.c, (chr_gesture_t)b->gesture, (chr_eyes_t)b->eyes, b->blush ? (float)b->blush * 0.01f : -1.0f);
    if (b->from) chr_room_light_now(b->from);
    if (b->light) {
        const unsigned steps = b->steps ? b->steps : 1U;
        chr_room_light(b->light, steps, b->ms / steps, true);
    }
    if (b->flags & B_CREASE) chr_crease(s.c, 1.0f, CREASE_MS);
    if (b->flags & B_DING) ding();
    if (b->flags & B_WAKE) fetch_waking();
    if (b->flags & B_CLINK) clink();
    if (b->flags & B_FLICK) flick();
    if (b->flags & B_HEART) rise(FX_HEART_SMALL, (float)s.c->fig.face_x + 130.0f, (float)s.c->fig.eye_y + 190.0f, 0.8f);
    /* (Where the marks by her head are: above it, to the left; clear of the page's buttons on the right.) */
    if (b->flags & B_HUM) rise(FX_NOTE, chr_side_x(s.c) + CHR_SIDE * 7.0f, (float)s.c->fig.brow_y - 30.0f, 0.9f);
    if (s.scene == CHR_SCENE_TEA && index == TEA_SIP_BEAT) s.drank = true;
    /* A moment within a long beat: a third to three fifths of the way. */
    if ((b->flags & (B_AMUSED | B_DOODLE)) && s.moment) {
        s.moment_at = s.length_ms * between(0.33f, 0.6f);
        s.moment_end = s.moment_at + (float)AMUSED_MS;
        s.moment_done = false;
    }
    desk(b);
    words(b->flags & B_SAY ? line() : b->words, b->hint);
    CHR_MARK("BEAT %s %u", chr_scene_names[s.scene], index);
}

static bool sleeping_scene(uint8_t scene) { return scene == CHR_SCENE_DOZE || scene == CHR_SCENE_NIGHT || scene == CHR_SCENE_BEDTIME; }
static bool goodnight_scene(uint8_t scene) { return scene == CHR_SCENE_GOODNIGHT || scene == CHR_SCENE_GOODNIGHT_SOFT; }
static bool note_shut(void) { return d.clock_ms < d.note_shut_ms; }

/* How long she waits, alone, before she takes something up: twice as long late at night. */
static float own_wait(void)
{
    const float wait = between((float)WAIT_MIN_MS, (float)WAIT_MAX_MS);
    return s.hour >= 0 && chr_time_late(s.hour) ? 2.0f * wait : wait;
}

/* What often comes next, after she did a thing to its end (08 第七节 常接在一起的事): after a long read she stretches,
 * and then has tea; writing, she rests her chin on her hand and thinks, then writes on; late at night, writing, she
 * yawns, and after a yawn there she is drowsy. */
static uint8_t follows(uint8_t scene)
{
    const unsigned roll = rnd() % 10U;
    switch (scene) {
    case CHR_SCENE_READ: return roll < 5U ? CHR_SCENE_STRETCH : CHR_SCENE_NONE;
    case CHR_SCENE_STRETCH: return roll < 5U ? CHR_SCENE_TEA : CHR_SCENE_NONE;
    case CHR_SCENE_WRITE: return late() ? (roll < 6U ? CHR_SCENE_YAWN : CHR_SCENE_NONE) : roll < 4U ? CHR_SCENE_CHIN : CHR_SCENE_NONE;
    case CHR_SCENE_CHIN: return d.recent[0] == CHR_SCENE_WRITE && roll < 5U ? CHR_SCENE_WRITE : CHR_SCENE_NONE;
    default: return CHR_SCENE_NONE;
    }
}

static void finish(bool cut)
{
    const scene_t *scene = &scenes[s.scene];
    const beat_t *last = &scene->beats[scene->count - 1U];
    /* Done to its end, not put down because somebody came. */
    const bool whole = !cut && !s.cut && !s.hurry;
    /* She has met you once she has bowed, or said who she is when you spoke first. */
    if (s.scene == CHR_SCENE_MEET && (s.beat >= MEET_BOW || s.cut)) d.met = true;
    if (s.scene == CHR_SCENE_TEA && s.drank) {
        if (d.cup) --d.cup;
        d.tea_ms = d.clock_ms;
    }
    if (goodnight_scene(s.scene) && !cut && !s.cut) s.bedtime = true;
    if (s.scene == CHR_SCENE_TAP_NOTE) d.note_shut_ms = d.clock_ms + (double)NOTE_SHUT_MS;
    if (s.scene == CHR_SCENE_YAWN && whole && late()) s.drowsy = true;
    if (s.scene == CHR_SCENE_CARD) chr_card(s.c, 0U);
    if (s.flicked) flick();     /* (cut short with the lamp flicked: as it was) */
    s.follow = whole && scene->own && !scene->small ? follows(s.scene) : CHR_SCENE_NONE;
    /* (Taken up again after something cut it short, it is still the one thing.) */
    if (scene->own && !scene->small && d.recent[0] != s.scene) {
        d.recent[1] = d.recent[0];
        d.recent[0] = s.scene;
    }
    if (scene->small) d.small_last = s.scene;
    /* Asleep, she stays so (the screen is dark by now); otherwise she is herself again. */
    s.asleep = !cut && sleeping_scene(s.scene);
    if (!s.asleep) chr_undirect(s.c);
    desk(NULL);
    s.linger_ms = !cut && (last->flags & B_LINGER) ? (float)LINGER_MS : 0.0f;
    if (!s.linger_ms) words(NULL, NULL);
    if (cut || s.cut) ++s.info.cut;
    CHR_MARK("SCENE %s %s", chr_scene_names[s.scene], cut ? "cut" : "done");
    s.scene = CHR_SCENE_NONE;
    s.hurry = false;
    s.moment = MOMENT_NONE;
    s.peeking = false;
    /* The time of day's light, again from here; after good night the lamp she turned off stays off. */
    s.lit = s.bedtime ? (uint8_t)chr_time_of(s.hour) : TIME_NONE;
    /* After a small thing the wait goes on; after anything else it begins again (shorter, when something follows). */
    if (!scene->small) {
        s.idle_ms = 0.0f;
        s.own_wait_ms = s.follow ? between((float)FOLLOW_MIN_MS, (float)FOLLOW_MAX_MS) : own_wait();
        s.filled = false;
    }
    const uint8_t then = s.then, queued = s.queued;
    s.then = s.queued = CHR_SCENE_NONE;
    if (!cut && then) chr_scenes_play((chr_scene_t)then);
    else if (!cut && queued) chr_scenes_play((chr_scene_t)queued);
}

void chr_scenes_start(chr_t *c, const chr_scene_now_t *now)
{
    memset(&s, 0, sizeof(s));
    s.c = c;
    if (!d.rng) d.rng = (uint32_t)(uintptr_t)c ^ 0x2545F491U;
    s.hour = now->hour;
    s.day = now->day;
    s.fresh = true;
    s.lit = (uint8_t)chr_time_of(now->hour);
    s.lit_blind = now->hour < 0;
    s.own_wait_ms = own_wait();
    chr_room_light_now(light_of((chr_time_t)s.lit));
    chr_sleepy(c, now->hour >= 0 && chr_time_late(now->hour));
    desk(NULL);
    d.resume = CHR_SCENE_NONE;      /* (a new page: what was cut short on the last is over) */
}

void chr_scenes_play(chr_scene_t scene)
{
    if (!s.c) return;
    if (s.scene) {
        s.then = CHR_SCENE_NONE;
        finish(true);
    }
    if (scene <= CHR_SCENE_NONE || scene >= CHR_SCENE_COUNT) return;
    s.scene = (uint8_t)scene;
    s.cut = false;
    s.hurry = false;
    s.drank = false;
    s.asleep = false;
    s.linger_ms = 0.0f;
    s.skip = 0;
    if (scene != CHR_SCENE_BEDTIME) s.bedtime = false;
    if (scene == CHR_SCENE_WAKE_LATE) s.night_talk = true;
    if (scene == CHR_SCENE_WAKE_MORNING) d.morning_day = s.day;
    if (scene == CHR_SCENE_TEA) {
        /* An empty cup is a fresh pot: full, and hot for a while. */
        if (!d.cup) {
            d.cup = CUP_FULL;
            d.hot_ms = HOT_MS;
        }
        if (d.tea_day != s.day) d.teas = 0;
        d.tea_day = s.day;
        ++d.teas;
        if (s.hour >= 15 && s.hour < 17) d.afternoon_tea_day = s.day;
    }
    /* Taking something up anew, she does not go back to what was cut short before. */
    if (scenes[scene].own && !scenes[scene].small) d.resume = CHR_SCENE_NONE;
    if (scene == CHR_SCENE_LAMP_LATE) {
        d.forgot_day = -1;
        s.dark_seen = false;
    }
    if (scene == CHR_SCENE_FESTIVAL) d.festival_day = s.day;
    if (scene == CHR_SCENE_CARD || scene == CHR_SCENE_CAKE) {
        s.card_n = (uint16_t)(s.day >= 0 && s.met_day > 0 && s.day >= s.met_day ? s.day - s.met_day + 1 : 0);
        if (scene == CHR_SCENE_CARD) chr_card(s.c, s.card_n);
        d.card_day = d.card_out = s.day;
    }
    if (scene == CHR_SCENE_CAKE) {
        d.cake_day = s.day;
        d.candle_ms = d.clock_ms + (double)CANDLE_MS;
    }
    if (scene == CHR_SCENE_DOZE_BOOK) d.doze_day = night_of();
    if (scene == CHR_SCENE_WISH) d.wish_day = night_of();
    /* A moment in her own time: a smile over one book in four; writing, a heart in her notebook one time in eight, and
     * one in four her eyes come up to you (where the pack has that picture). */
    s.moment = MOMENT_NONE;
    if (scene == CHR_SCENE_READ && rnd() % 4U == 0U) s.moment = MOMENT_AMUSED;
    else if (scene == CHR_SCENE_WRITE) {
        const unsigned roll = rnd() % 8U;
        s.moment = roll == 0U ? MOMENT_DOODLE : roll < 3U && has_picture(G(PEEK)) ? MOMENT_PEEK : MOMENT_NONE;
    }
    /* What is left out this time: a beat played three times in ten, and blowing on tea that is not hot; the cup held
     * out when it is empty, or the smile about an empty one when it is not. */
    for (unsigned i = 0; i < scenes[scene].count; ++i) {
        const uint32_t flags = scenes[scene].beats[i].flags;
        if (((flags & B_SOMETIMES) && rnd() % 10U >= 3U) || ((flags & B_BLOW) && !hot())) s.skip |= 1U << i;
    }
    if (scene == CHR_SCENE_TAP_CUP) s.skip |= hot() ? 1U << TAP_CUP_EMPTY : (1U << TAP_CUP_EMPTY) - 1U;
    /* (Dozing over her book, she looks up from it only when somebody comes while she still reads: put_down().) */
    if (scene == CHR_SCENE_DOZE_BOOK) s.skip |= 1U << DOZE_UP | 1U << (DOZE_UP + 1U);
    ++s.info.played;
    s.info.scene = (uint8_t)scene;
    s.info.waited_ms = s.info.wait_max_ms = 0;
    unsigned first = 0;
    while (first + 1U < scenes[scene].count && (s.skip >> first & 1U)) ++first;
    begin(first);
}

chr_scene_t chr_scenes_playing(void) { return (chr_scene_t)s.scene; }

bool chr_scenes_met(void)
{
    const bool met = d.met;
    d.met = false;
    return met;
}

/* On through the beats; true when the scene has been played out. */
static bool advance(float dt)
{
    const scene_t *scene = &scenes[s.scene];
    s.beat_ms += dt;
    /* (A first meeting cut short ends with who she is; a wake that something follows leaves out its last words.) */
    unsigned next = after(s.beat);
    if (s.then && !scene->own && next + 1U == scene->count && s.beat + 1U < scene->count) next = scene->count;
    const bool last = next >= scene->count || (s.scene == CHR_SCENE_MEET && s.cut);
    /* The next picture is asked for while this beat shows, and waited for a little when it is late; in her own time
     * also the first of putting it down, which may come at any moment. */
    bool ready = true, peek_ready = false;
    if (!last) {
        uint8_t ahead[3] = {scene->beats[next].gesture, 0, 0};
        unsigned n = 1;
        if (scene->own && scene->down && s.beat < scene->down && next != scene->down) ahead[n++] = scene->beats[scene->down].gesture;
        ready = chr_fetch(s.c, ahead, n);
    }
    /* (The picture of her peeking, while the moment is to come.) */
    if (s.moment == MOMENT_PEEK && !s.moment_done && !s.hurry) {
        static const uint8_t peek[] = {G(PEEK)};
        peek_ready = chr_fetch(s.c, peek, 1);
    }
    if (scene->beats[s.beat].flags & B_PAGES && (s.page_ms += dt) >= (float)PAGE_MS) {
        s.page_ms = between(-3000.0f, 3000.0f);
        chr_turn_page(s.c);
    }
    /* A moment within the beat (not while she puts it down): a smile comes into her eyes over her book, and goes; a
     * little heart rises from the page she writes; her eyes come up from the page to you for a moment, and go back
     * down (once the picture of that is there; seen, she is caught: caught()). */
    if (s.moment && !s.hurry && (scene->beats[s.beat].flags & (B_AMUSED | B_DOODLE))) {
        const beat_t *b = &scene->beats[s.beat];
        if (!s.moment_done && s.beat_ms >= s.moment_at && (s.moment != MOMENT_PEEK || peek_ready)) {
            s.moment_done = true;
            if (s.moment == MOMENT_AMUSED) chr_direct(s.c, (chr_gesture_t)b->gesture, CHR_EYES_SMILE, -1.0f);
            else if (s.moment == MOMENT_PEEK) {
                chr_direct(s.c, G(PEEK), CHR_EYES_FREE, -1.0f);
                s.peeking = true;
                s.moment_end = s.beat_ms + (float)PEEK_MS;
            } else doodle();
            CHR_MARK("MOMENT %u", (unsigned)s.moment);
        } else if (s.moment != MOMENT_DOODLE && s.moment_done && s.moment_end > 0.0f && s.beat_ms >= s.moment_end) {
            s.moment_end = 0.0f;
            s.peeking = false;
            chr_direct(s.c, (chr_gesture_t)b->gesture, (chr_eyes_t)b->eyes, -1.0f);
        }
    }
    if (s.beat_ms < s.length_ms) return false;
    if (!ready && !s.hurry && s.wait_ms < (float)WAIT_MOST_MS) {
        s.wait_ms += dt;
        s.info.waited_ms += (uint32_t)dt;
        if ((uint32_t)s.wait_ms > s.info.wait_max_ms) s.info.wait_max_ms = (uint32_t)s.wait_ms;
        return false;
    }
    if (last) {
        finish(false);
        return true;
    }
    /* What this beat ran over (by a step's length at most) the next one has had already. */
    const float over = s.wait_ms > 0.0f ? 0.0f : s.beat_ms - s.length_ms;
    begin(next);
    s.beat_ms = over;
    return false;
}

/* She peeked at you from her writing, and you saw it (a finger, a tap): her eyes go back down at once; `then` after. */
static void caught(uint8_t then)
{
    d.resume = CHR_SCENE_NONE;
    chr_scenes_play(CHR_SCENE_PEEK_CAUGHT);
    s.then = then;
}

/* Somebody came while she was at something of her own: she puts it down (within HURRY_MS), and `then` follows. */
static void put_down(uint8_t then)
{
    const scene_t *scene = &scenes[s.scene];
    s.then = then;
    if (s.hurry) return;
    /* Dozing over her book: asleep, she wakes as one touched (or called, to a talk: she listens); waking already, she
     * wakes on as she was (quickly, for a talk); still reading, she looks up from her book. */
    if (s.scene == CHR_SCENE_DOZE_BOOK && s.beat >= DOZE_ASLEEP && s.beat < DOZE_UP) {
        if (s.beat == DOZE_ASLEEP) {
            const bool talk = s.talk_was;
            finish(true);
            chr_scenes_play(talk ? CHR_SCENE_WAKE_WORD : CHR_SCENE_WAKE_TOUCH);
            s.then = then;
            return;
        }
        s.hurry = true;
        s.hurry_ms = s.talk_was ? (float)HURRY_MS / (float)(DOZE_UP - s.beat) : (float)UINT16_MAX;
        if (s.length_ms - s.beat_ms > s.hurry_ms) s.length_ms = s.beat_ms + s.hurry_ms;
        return;
    }
    if (s.scene == CHR_SCENE_DOZE_BOOK) s.skip &= ~(1U << DOZE_UP | 1U << (DOZE_UP + 1U));
    /* What she goes back to after (08 第七节): her book, her writing, her thinking, if she was still at it. */
    const bool at_it = s.scene == CHR_SCENE_CHIN || (scene->down && s.beat < scene->down);
    if ((s.scene == CHR_SCENE_READ || s.scene == CHR_SCENE_WRITE || s.scene == CHR_SCENE_CHIN) && at_it) {
        d.resume = s.scene;
        d.resume_ms = d.clock_ms;
    }
    if (!scene->down) {
        s.hurry = true;
        finish(false);
        return;
    }
    /* What is left of putting it down, in HURRY_MS: each beat its share. */
    s.hurry = true;
    const unsigned from = s.beat < scene->down ? scene->down : s.beat;
    s.hurry_ms = (float)HURRY_MS / (float)(scene->count - from);
    if (s.beat < scene->down) begin(scene->down);
    else if (s.length_ms - s.beat_ms > s.hurry_ms) s.length_ms = s.beat_ms + s.hurry_ms;
}

static bool away_long(int32_t seen_day)
{
    return s.day >= 0 && seen_day >= 0 && s.day - seen_day >= AWAY_DAYS && d.seen_day < 0;
}

/* Somebody is there (a finger came down, a talk began, the screen was woken): she was alone till now. What she does
 * about it: after days, "很久不见"; after half an hour, "你回来了" (not when called to a talk: she listens at once). */
static uint8_t welcome(const chr_scene_now_t *now, bool talk)
{
    const bool away = away_long(now->seen_day);
    const bool back = d.clock_ms - d.last_ms >= (double)BACK_MS;
    /* The comings of a day: the first, and each after half an hour alone. */
    if (s.day >= 0 && d.visit_day != s.day) {
        d.visit_day = s.day;
        d.visits = 0;
    }
    if (back || !d.visits) d.visits = (uint8_t)(d.visits < 99U ? d.visits + 1U : 99U);
    d.last_ms = d.clock_ms;
    d.came = true;
    if (s.day >= 0) d.seen_day = s.day;
    s.idle_ms = 0.0f;
    s.drowsy = false;
    s.was = s.scene;
    /* (Before the day and the stored one are known, whether it was days is still to be seen: below.) */
    if (s.day >= 0 && now->seen_day >= -1) s.fresh = false;
    if (talk) return CHR_SCENE_NONE;
    /* She made a wish a moment ago, and you saw it. */
    if (!away && d.wish_ms > 0.0 && d.clock_ms - d.wish_ms < (double)WISH_SEEN_MS) {
        d.wish_ms = 0.0;
        return CHR_SCENE_WISH_SECRET;
    }
    /* She forgot the lamp, and sees now that it is dark. */
    if (!away && lamp_forgotten()) return CHR_SCENE_LAMP_LATE;
    return away ? CHR_SCENE_AWAY : back ? CHR_SCENE_BACK : CHR_SCENE_NONE;
}

/* Left alone she takes up something the hour has for her: not one of the last two, tea three times a day at most (and
 * once between 3 and 5 in the afternoon, before anything else). */
static chr_scene_t pick(void)
{
    const uint8_t *from = day_own;
    unsigned count = sizeof(day_own);
    const int h = s.hour;
#define FROM(list) (from = list, count = sizeof(list))
    if (h >= 6 && h < 10) FROM(morning_own);
    else if (h >= 10 && h < 15) FROM(day_own);
    else if (h >= 15 && h < 17) FROM(afternoon_own);
    else if (h == 17) FROM(dusk_own);
    else if (h >= 18 && h < 23) FROM(evening_own);
    else if (h >= 0) FROM(late_own);
#undef FROM
    const bool teas_left = d.tea_day != s.day || d.teas < TEAS;
    /* What follows what she did last, if it may be now (tea, when there is some left today; her notebook, when it is
     * not to stay shut). */
    const uint8_t follow = s.follow;
    s.follow = CHR_SCENE_NONE;
    if (follow && (follow != CHR_SCENE_TEA || teas_left) && (follow != CHR_SCENE_WRITE || !note_shut())) return (chr_scene_t)follow;
    if (h >= 15 && h < 17 && teas_left && d.afternoon_tea_day != s.day) return CHR_SCENE_TEA;
    /* The seldom things, once a night each: a wish to the moon in her window (one time in four at the Mid-Autumn
     * Festival); dozing off over her book of an afternoon or evening. */
    if (s.moon && (h >= 18 || h < 5) && d.wish_day != night_of() && has_picture(G(WISH)) &&
        rnd() % (s.big_moon ? (unsigned)WISH_FESTIVAL : (unsigned)SELDOM) == 0U)
        return CHR_SCENE_WISH;
    if (((h >= 13 && h < 17) || h >= 19) && d.doze_day != night_of() && rnd() % SELDOM == 0U) return CHR_SCENE_DOZE_BOOK;
#define FREE(scene) ((scene) != CHR_SCENE_TEA || teas_left) && ((scene) != CHR_SCENE_WRITE || !note_shut())
    uint8_t can[4];
    unsigned n = 0;
    for (unsigned i = 0; i < count; ++i)
        if (from[i] != d.recent[0] && from[i] != d.recent[1] && FREE(from[i])) can[n++] = from[i];
    /* (Few to choose from: not the last one, or, with only the window at dusk, the window again.) */
    for (int pass = 1; !n && pass < 3; ++pass)
        for (unsigned i = 0; i < count; ++i)
            if ((pass == 2 || from[i] != d.recent[0]) && FREE(from[i])) can[n++] = from[i];
#undef FREE
    return n ? (chr_scene_t)can[rnd() % n] : CHR_SCENE_NONE;
}

/* A small thing while she waits (one time in three, halfway through the wait): not the last one; late at night only
 * slow blinks. */
static chr_scene_t small_thing(void)
{
    if (rnd() % 3U) return CHR_SCENE_NONE;
    if (late()) return CHR_SCENE_BLINK;
    static const uint8_t things[] = {CHR_SCENE_BLINK, CHR_SCENE_TILT, CHR_SCENE_HUM};
    unsigned i = rnd() % 3U;
    if (things[i] == d.small_last) i = (i + 1U) % 3U;
    return (chr_scene_t)things[i];
}

/* The card of a day to remember (the 7th, 30th, 100th, 365th since she met you; the day she met you is the first). */
static bool card_due(const chr_scene_now_t *now)
{
    if (s.day < 0 || now->met_day <= 0 || now->card_day == -2 || now->card_day == s.day || d.card_day == s.day) return false;
    const int32_t n = s.day - now->met_day + 1;
    return n == 7 || n == 30 || n == 100 || n == 365;
}

/* Good night, as she says it: the wave and the hand at her chest by turns. */
static chr_scene_t goodnight_pick(void)
{
    d.soft_last = !d.soft_last;
    return d.soft_last ? CHR_SCENE_GOODNIGHT : CHR_SCENE_GOODNIGHT_SOFT;
}

static bool late_evening(int hour) { return hour >= 0 && (hour >= 22 || hour < 5); }

bool chr_scenes_step(uint32_t dt_ms, const chr_scene_now_t *now)
{
    if (!s.c) return false;
    const float dt = (float)dt_ms;
    d.clock_ms += dt;
    d.hot_ms = d.hot_ms > dt_ms ? d.hot_ms - dt_ms : 0U;
    s.hour = now->hour;
    s.day = now->day;
    s.met_day = now->met_day;
    s.holiday = now->holiday;
    s.season = now->season;
    s.moon = now->moon;
    s.big_moon = now->big_moon;
    s.snow = now->snow;
    /* The year's cake comes and goes with its day, and its candle burns out. */
    if (cake_today() != s.cake_set || (s.candle && d.clock_ms >= d.candle_ms))
        desk(s.scene ? &scenes[s.scene].beats[s.beat] : NULL);
    chr_sleepy(s.c, now->hour >= 0 && chr_time_late(now->hour));
    if (now->hour >= 0 && !chr_time_late(now->hour)) s.night_talk = s.drowsy = false;
    if (!s.scene && !s.asleep && !hot()) chr_steam(s.c, 0.0f, 0.0f);    /* the tea on the desk has gone cold */
    const bool talk_began = now->talk && !s.talk_was, talk_ended = !now->talk && s.talk_was;
    s.talk_was = now->talk;
    /* Her last words stay until somebody answers, or for a while. */
    if (s.linger_ms > 0.0f && ((s.linger_ms -= dt) <= 0.0f || now->talk || now->touched || now->pressed)) {
        s.linger_ms = 0.0f;
        words(NULL, NULL);
    }
    bool ended = false;
    /* Somebody is there. */
    if (talk_began || now->pressed || now->touched) {
        /* After good night, somebody still there: she does not go to sleep after all. */
        s.bedtime = false;
        if (goodnight_scene(s.scene)) s.cut = true;
        const uint8_t then = welcome(now, now->talk);
        if (s.peeking && !now->talk) caught(then);
        else if (s.scene && scenes[s.scene].own) put_down(then);
        else if (!s.scene && then && !s.asleep) chr_scenes_play((chr_scene_t)then);
        s.resume_wait_ms = 0.0f;
    }
    if (s.scene && now->talk && !scenes[s.scene].through_talk && !s.hurry) {
        if (s.scene == CHR_SCENE_MEET && s.beat < MEET_BOW) {
            /* Spoken to before she has bowed: who she is, in a moment, and then she listens. */
            if (!s.cut) {
                s.cut = true;
                chr_room_light_now(LIGHT(EVENING));
                begin(MEET_INTRO);
                s.length_ms = (float)MEET_CUT_MS;
            }
        } else if (scenes[s.scene].own) {
            put_down(CHR_SCENE_NONE);
        } else if (!(s.scene == CHR_SCENE_MEET && s.cut)) {
            finish(true);
            ended = true;
        }
    }
    /* A talk that begins soon after she held out her tea to you: your answer, and she laughs. */
    if (talk_began && d.offer_ms > 0.0 && d.clock_ms - d.offer_ms < (double)OFFER_MS) {
        d.offer_ms = 0.0;
        if (!s.scene) chr_scenes_play(CHR_SCENE_LAUGH);
        else if (s.hurry) s.then = CHR_SCENE_LAUGH;
    }
    if (s.scene && advance(dt)) ended = true;
    /* A talk is over. The first since she met you: its moment, once her last words have been heard, instead of the
     * wave (and good night after it, if it was said late). A talk late in the evening that said good night: she says
     * it too, and sleeps. */
    if (talk_ended) d.last_ms = d.clock_ms;      /* (somebody was there till now) */
    if (talk_ended && lamp_forgotten()) s.dark_seen = true;
    if (talk_ended && now->first_talk && !d.first_played && !s.first_due) {
        s.first_due = true;
        s.first_night = now->goodnight && late_evening(now->hour);
        chr_no_bye(s.c);
    } else if (talk_ended && now->goodnight && late_evening(now->hour) && !s.scene) chr_scenes_play(goodnight_pick());
    if (s.first_due && !now->talk && !s.scene && !chr_parting(s.c)) {
        s.first_due = false;
        d.first_played = d.talked_out = true;
        chr_scenes_play(CHR_SCENE_FIRST_TALK);
        if (s.first_night) s.then = (uint8_t)goodnight_pick();
    }
    /* Somebody came before the day was known: it is that day. */
    if (d.came && d.seen_day < 0 && !s.fresh && s.day >= 0) d.seen_day = s.day;
    if (!s.scene) {
        /* Between scenes the room goes to the light of the time, by and by and only while she keeps still; the
         * first light of a page is there at once (chr_scenes_start()). At dusk the lamp comes on with a scene of its
         * own, once a day, when she is free for it (till 7 in the evening; meanwhile the light waits); one evening in
         * four she forgets it, and the room goes dark around her until somebody comes (lamp_late[]). */
        const uint8_t time = (uint8_t)chr_time_of(now->hour);
        const bool lamp_due = time == CHR_TIME_EVENING && now->hour < 19 && d.lamp_day != now->day &&
                              chr_room_target_named() == CHR_LIGHT_DAY;
        if (lamp_due && !now->talk && s.linger_ms <= 0.0f && !s.asleep) {
            d.lamp_day = now->day;
            if (rnd() % 4U == 0U) {
                d.forgot_day = now->day;
                chr_room_light(&dusk_dark, DRIFT_STEPS, DRIFT_STEP_MS, false);
                s.lit = time;
                CHR_MARK("LAMP forgot");
            } else chr_scenes_play(CHR_SCENE_LAMP);
        } else if (time != s.lit && !lamp_due) {
            /* The hour known at last (the clock set after the page came): its light in a moment, not a minute. */
            if (s.lit_blind && now->hour >= 0) chr_room_light(light_of((chr_time_t)time), FIRST_STEPS, FIRST_STEP_MS, true);
            else chr_room_light(light_of((chr_time_t)time), DRIFT_STEPS, DRIFT_STEP_MS, false);
            s.lit = time;
        }
        s.lit_blind = now->hour < 0;
    }
    if (!s.scene) {
        /* The page has come on after days without anybody (once the day and the last day you were here are known), in
         * the light of the hour, which comes in a moment then (above). */
        if (s.fresh && now->day >= 0 && now->seen_day >= -1 && !now->talk) {
            s.fresh = false;
            if (d.clock_ms < (double)AWAY_START_MS && !s.asleep && away_long(now->seen_day)) {
                (void)welcome(now, false);
                chr_scenes_play(CHR_SCENE_AWAY);
            }
        }
    }
    const bool free = !s.scene && !now->talk && !s.asleep && !s.bedtime && s.linger_ms <= 0.0f && !chr_directed(s.c);
    if (d.resume && (d.clock_ms - d.resume_ms > (double)RESUME_MS || (d.resume == CHR_SCENE_WRITE && note_shut())))
        d.resume = CHR_SCENE_NONE;
    if (free && !s.first_due && !s.fresh && chr_quiet(s.c)) {
        /* What is for somebody who is there (in the last ten minutes; or the page just came on): a dark room seen
         * after a talk; the card of a day to remember; the word for a holiday. Then what a talk or a tap cut short,
         * a moment after. */
        const bool there = d.clock_ms - d.last_ms < (double)CARD_SEEN_MS;
        if (lamp_forgotten() && s.dark_seen) chr_scenes_play(CHR_SCENE_LAMP_LATE);
        else if (there && card_due(now)) chr_scenes_play(s.day - now->met_day + 1 == 365 ? CHR_SCENE_CAKE : CHR_SCENE_CARD);
        else if (there && s.day >= 0 && d.festival_day != s.day && now->met_day >= 0 && holiday_line(now->holiday))
            chr_scenes_play(CHR_SCENE_FESTIVAL);
        else if (d.resume && (s.resume_wait_ms += dt) >= (float)RESUME_WAIT_MS) {
            const uint8_t again = d.resume;
            d.resume = CHR_SCENE_NONE;
            s.resume_wait_ms = 0.0f;
            CHR_MARK("RESUME %s", chr_scene_names[again]);
            chr_scenes_play((chr_scene_t)again);
        }
    } else s.resume_wait_ms = 0.0f;
    /* Her own time: alone long enough, she takes something up; halfway through the wait, now and then, a small thing. */
    if (free && !s.scene && !d.resume && !s.first_due) {
        if ((s.idle_ms += dt) >= s.own_wait_ms) {
            const chr_scene_t next = pick();
            if (next) chr_scenes_play(next);
            else s.idle_ms = 0.0f;
        } else if (!s.filled && !s.follow && s.idle_ms >= 0.5f * s.own_wait_ms) {
            s.filled = true;
            const chr_scene_t thing = small_thing();
            if (thing) chr_scenes_play(thing);
        }
    } else if (!s.scene) s.idle_ms = 0.0f;
    s.info.beat = s.beat;
    return ended;
}

uint32_t chr_scenes_farewell(uint32_t *fade_ms)
{
    if (!s.c) return 0;
    d.resume = CHR_SCENE_NONE;      /* (asleep, she does not go back to it) */
    chr_scenes_play(s.bedtime ? CHR_SCENE_BEDTIME : chr_time_late(s.hour) ? CHR_SCENE_NIGHT : CHR_SCENE_DOZE);
    /* Drowsy, she has yawned already. (Drowsy she stays till she is woken or somebody comes: the screen's shorter
     * timeout, chr_scenes_sooner(), holds while she lays her head down, or the screen would call the farewell off.) */
    if (s.scene == CHR_SCENE_NIGHT && s.drowsy) {
        s.skip |= 1U;
        begin(1);
    }
    uint32_t total = 0;
    for (unsigned i = 0; i < scenes[s.scene].count; ++i)
        if (!(s.skip >> i & 1U)) total += scenes[s.scene].beats[i].ms;
    if (fade_ms) *fade_ms = total / 2U;
    return total;
}

void chr_scenes_stay(void)
{
    if (!s.c) return;
    s.bedtime = false;
    /* Still sitting, she simply stays; asleep already, she wakes as one touched. */
    if (sleeping_scene(s.scene) && s.beat == 0) finish(true);
    else if (sleeping_scene(s.scene) || s.asleep) chr_scenes_play(CHR_SCENE_WAKE_TOUCH);
}

void chr_scenes_woken(uint32_t slept_ms, bool by_word, const chr_scene_now_t *now)
{
    s.hour = now->hour;
    s.day = now->day;
    /* A screen that was dark for a moment only did not see her fall asleep, unless she did. */
    if (!s.c || (!s.asleep && !by_word && slept_ms < 3000U)) return;
    s.bedtime = false;
    s.drowsy = false;
    /* Woken after days without anybody, she wakes, and then it is "很久不见" (not when called by her name). */
    const uint8_t then = welcome(now, by_word);
    /* Woken late at night, by a touch or by her name, she sleeps again a minute after you (chr_scenes_sooner()). */
    s.night_talk = chr_time_late(s.hour);
    if (by_word) chr_scenes_play(CHR_SCENE_WAKE_WORD);
    else if (chr_time_late(s.hour)) chr_scenes_play(CHR_SCENE_WAKE_LATE);
    else if (s.hour >= 5 && s.hour < 10 && s.day >= 0 && s.day != d.morning_day) chr_scenes_play(CHR_SCENE_WAKE_MORNING);
    else chr_scenes_play(CHR_SCENE_WAKE_TOUCH);
    if (then == CHR_SCENE_AWAY) s.then = CHR_SCENE_AWAY;
}

void chr_scenes_pass(uint32_t ms)
{
    d.clock_ms += ms;
    d.hot_ms = d.hot_ms > ms ? d.hot_ms - ms : 0U;
}

int32_t chr_scenes_seen_day(void) { return d.seen_day; }

void chr_scenes_peek(void)
{
    if (!s.c) return;
    chr_scenes_play(CHR_SCENE_WRITE);
    if (s.scene != CHR_SCENE_WRITE || !has_picture(G(PEEK))) return;
    s.moment = MOMENT_PEEK;
    s.moment_at = 2500.0f;
    s.moment_end = 0.0f;
    s.moment_done = false;
    if (s.length_ms < 8000.0f) s.length_ms = 8000.0f;
}

void chr_scenes_next(void)
{
    if (!s.c || s.scene) return;
    s.idle_ms = s.own_wait_ms;
    d.resume = CHR_SCENE_NONE;      /* (something new, not what was cut short) */
}

void chr_scenes_quiet(uint32_t minutes) { d.last_ms = d.clock_ms - (double)minutes * 60000.0; }

void chr_scenes_unseen(void)
{
    d.seen_day = -1;
    d.came = false;
}

void chr_scenes_lines(const char **said, const char **hint)
{
    *said = s.words;
    *hint = s.hint;
}

uint32_t chr_scenes_sooner(void)
{
    if (!s.c || s.talk_was) return 0U;
    /* Also while she falls asleep (the screen's farewell is kept by the same timeout that began it), and while she is
     * at something of her own (which does not keep the screen on). */
    const bool free = !s.scene || sleeping_scene(s.scene) || scenes[s.scene].own;
    if (s.bedtime && free) return (uint32_t)BEDTIME_MS;
    /* Late at night, drowsy after a yawn: she lays her head down in a moment. */
    if (s.drowsy && free) return (uint32_t)DROWSY_MS;
    return s.night_talk && free ? (uint32_t)NIGHT_AWAKE_MS : 0U;
}

void chr_scenes_info(chr_scenes_info_t *out)
{
    *out = s.info;
    out->scene = s.scene;
    out->hour = (int16_t)s.hour;
    out->night_talk = s.night_talk;
    out->talk = s.talk_was;
    out->day = s.day;
    out->seen_day = d.seen_day;
    out->idle_ms = (uint32_t)s.idle_ms;
    out->wait_ms = (uint32_t)s.own_wait_ms;
    out->quiet_ms = (uint32_t)(d.clock_ms - d.last_ms);
    out->hot_ms = d.hot_ms;
    out->recent[0] = d.recent[0];
    out->recent[1] = d.recent[1];
    out->teas = d.tea_day == s.day ? d.teas : 0U;
    out->cup = d.cup;
    out->lamp_lit = d.lamp_day == s.day && s.day >= 0;
    out->bedtime = s.bedtime;
    out->visits = d.visit_day == s.day ? d.visits : 0U;
    out->tap_spot = d.tap_spot;
    out->taps = d.taps;
    out->follow = s.follow;
    out->resume = d.resume;
    out->note_shut_ms = note_shut() ? (uint32_t)(d.note_shut_ms - d.clock_ms) : 0U;
    out->lamp_forgot = lamp_forgotten();
    out->drowsy = s.drowsy;
    out->moment = s.moment;
    out->beat = s.scene ? s.beat : 0U;
    out->peeking = s.peeking;
    out->cake = cake_today();
    out->candle = s.candle;
}

int32_t chr_scenes_card_day(void)
{
    const int32_t day = d.card_out;
    d.card_out = -1;
    return day;
}

bool chr_scenes_talked(void)
{
    const bool talked = d.talked_out;
    d.talked_out = false;
    return talked;
}

void chr_scenes_again(void)
{
    d.card_day = -1;
    d.first_played = false;
}

chr_spot_t chr_scenes_spot_at(int16_t x, int16_t y)
{
    if (!s.c) return CHR_SPOT_NONE;
    chr_rect_t box;
#define IN(r) (x >= (r).x && x < (r).x + (r).width && y >= (r).y && y < (r).y + (r).height)
    if (chr_prop_box(s.c, CHR_PROP_CUP, &box) && IN(box)) return CHR_SPOT_CUP;
    if ((chr_prop_box(s.c, CHR_PROP_NOTE_SHUT, &box) || chr_prop_box(s.c, CHR_PROP_NOTE_OPEN, &box)) && IN(box)) return CHR_SPOT_NOTE;
#undef IN
    chr_room_spots_t room;
    if (!chr_room_spots(&room)) return CHR_SPOT_NONE;
    /* The lamp: its shade and stem round the middle of its glow; the window: within its frame. */
    if (x >= room.lamp_x - 50 && x < room.lamp_x + 50 && y >= room.lamp_y - 56 && y < room.lamp_y + 110) return CHR_SPOT_LAMP;
    if (x < room.window_x1 - 16 && y >= 16 && y < room.window_y1 - 16) return CHR_SPOT_WINDOW;
    return CHR_SPOT_NONE;
}

chr_tap_t chr_scenes_tap(chr_spot_t spot)
{
    if (!s.c || spot <= CHR_SPOT_NONE || spot >= CHR_SPOTS) return CHR_TAP_GLANCE;
    /* The same thing again within a minute of the last tap on it: the second time a glance, then nothing (it is not a
     * button). */
    if (spot == d.tap_spot && d.clock_ms - d.tap_ms < (double)TAP_AGAIN_MS) d.taps = (uint8_t)(d.taps < 99U ? d.taps + 1U : 99U);
    else d.taps = 1;
    d.tap_spot = (uint8_t)spot;
    d.tap_ms = d.clock_ms;
    CHR_MARK("TAP %s %u", chr_spot_names[spot], (unsigned)d.taps);
    if (d.taps >= 3U) return CHR_TAP_IGNORED;
    if (d.taps == 2U) return CHR_TAP_GLANCE;
    static const uint8_t answer[CHR_SPOTS] = {CHR_SCENE_NONE, CHR_SCENE_TAP_CUP, CHR_SCENE_TAP_NOTE, CHR_SCENE_TAP_LAMP,
                                              CHR_SCENE_TAP_WINDOW};
    /* A talk first; asleep, or at the scenes of her day, she only looks. Busy with something of her own, she puts it
     * down first; saying hello (somebody just came: this tap), she does it after. */
    if (s.talk_was || s.asleep || s.bedtime || s.first_due) return CHR_TAP_GLANCE;
    if (s.scene) {
        if (scenes[s.scene].own) {
            put_down(answer[spot]);
            return CHR_TAP_TAKEN;
        }
        if ((s.scene == CHR_SCENE_BACK || s.scene == CHR_SCENE_LAMP_LATE || s.scene == CHR_SCENE_FESTIVAL ||
             s.scene == CHR_SCENE_PEEK_CAUGHT || s.scene == CHR_SCENE_WISH_SECRET) && !s.queued) {
            s.queued = answer[spot];
            return CHR_TAP_TAKEN;
        }
        return CHR_TAP_GLANCE;
    }
    chr_scenes_play((chr_scene_t)answer[spot]);
    return CHR_TAP_TAKEN;
}
