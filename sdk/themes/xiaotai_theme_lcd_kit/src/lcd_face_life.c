// SPDX-License-Identifier: MIT
#include "lcd_face_life.h"

#include <math.h>
#include <string.h>
#include "lcd_face.h"
#include "xiaotai/view.h"

/* Canvas pixels and milliseconds throughout. */
#define GAZE_X 13.0f
#define GAZE_Y 8.0f
#define CALM_MS 5000            /* quiet before the face starts doing things of its own */
#define POKE_MS 2000            /* taps closer together than this add up */
#define HOLD_MS 650             /* a finger resting this long is petting */
#define WINCE_MS 420            /* an eye that was tapped stays shut so long */
#define SLOW_HZ 0.5f            /* what sways slower is drift */
#define HOME_Y (-1.5f)          /* where the one in front of it is: a little above */
#define PI2 6.2831853f

/* What it does is something of a young dog: it looks at you and waits, tilts
 * its head at what it does not understand, wags when it is glad, leans into
 * a hand and asks for more. Few things, each small. */
typedef enum {
    ACT_NONE,
    ACT_GAZE,                   /* looks up at you, eyes bright, a slow blink */
    ACT_TILT,                   /* tilts its head, now and then once to each side */
    ACT_WAG,                    /* a small quick sway, as a tail would; glad eyes, the tongue out */
    ACT_PERK,                   /* something aside: a look, and back to you with a tilt */
    ACT_YAWN,
    ACT_SETTLE,                 /* a breath in, the lids grow heavy, a sigh */
    ACT_COUNT,
    /* answers, never chosen by chance */
    ACT_BOOP = ACT_COUNT,       /* a tap between the eyes: they squeeze shut, then bright */
    ACT_FLINCH,                 /* a tap on an eye: it pulls away, then looks at the finger */
    ACT_LICK,                   /* a tap on the mouth: it licks at it */
    ACT_TURN,                   /* a tap aside: it turns to it, curious */
    ACT_DIZZY,                  /* too many taps: the eyes go round */
    ACT_SHAKE,                  /* and it shakes that off */
    ACT_PET,                    /* a resting or stroking finger: eyes shut, it leans into it */
    ACT_MORE,                   /* the hand is gone: big bright eyes, more? */
    ACT_WAKE,
} act_t;

/* How each expression carries itself, by the name of its pose. `pop` is the
 * jump it enters with; the rest goes on for as long as it shows. */
typedef struct {
    const char *name;
    float pop;                  /* squash on entry: above 0 a stretch */
    float bounce, bounce_hz;    /* rise, pixels */
    float shake, shake_hz;      /* sway, pixels */
    float rock, rock_hz;        /* tilt */
    float linger;               /* what is left of the movement after the first seconds */
    bool rests;                 /* acts of its own may interrupt it */
} manner_t;

static const manner_t manners[] = {
    {"neutral", 0.10f, 0, 0, 0, 0, 0, 0, 0, true},
    {"happy", 0.35f, 2.6f, 2.2f, 0, 0, 1.2f, 1.1f, 0.25f, true},
    {"laughing", 0.45f, 2.4f, 5.5f, 0, 0, 1.6f, 2.7f, 0.45f, false},
    {"funny", 0.35f, 1.2f, 1.6f, 0, 0, 3.2f, 0.8f, 0.5f, true},
    {"sad", -0.10f, 0.8f, 0.25f, 0, 0, 0, 0, 1.0f, true},
    {"angry", 0.25f, 0, 0, 1.1f, 9.0f, 0, 0, 0.35f, false},
    {"crying", -0.10f, 0.9f, 3.2f, 0.7f, 4.6f, 0, 0, 0.6f, false},
    {"loving", 0.30f, 1.6f, 1.2f, 0, 0, 1.5f, 0.6f, 0.5f, true},
    {"embarrassed", 0.15f, 0.8f, 0.6f, 0, 0, 2.0f, 0.5f, 0.6f, true},
    {"surprised", 0.75f, 0, 0, 0, 0, 0, 0, 0, true},
    {"shocked", 0.95f, 0, 0, 0.8f, 12.0f, 0, 0, 0.15f, true},
    {"thinking", 0.10f, 0.8f, 0.35f, 0, 0, 2.4f, 0.22f, 1.0f, false},
    {"winking", 0.35f, 1.2f, 1.2f, 0, 0, 2.2f, 0.6f, 0.2f, true},
    {"cool", 0.25f, 0.6f, 0.5f, 0, 0, 1.4f, 0.4f, 0.6f, true},
    {"relaxed", 0.10f, 1.6f, 0.45f, 2.4f, 0.45f, 2.2f, 0.45f, 1.0f, true},
    {"delicious", 0.40f, 1.5f, 2.4f, 0, 0, 1.6f, 1.2f, 0.4f, true},
    {"kissy", 0.40f, 1.1f, 0.9f, 0, 0, 2.0f, 0.5f, 0.4f, true},
    {"confident", 0.30f, 0.6f, 0.4f, 0, 0, 1.6f, 0.3f, 0.6f, true},
    {"sleepy", 0, 2.6f, 0.16f, 0, 0, 2.2f, 0.11f, 1.0f, false},
    {"silly", 0.45f, 1.4f, 2.0f, 1.2f, 1.6f, 3.4f, 0.9f, 0.5f, true},
    {"confused", 0.20f, 0.6f, 0.5f, 0, 0, 4.0f, 0.38f, 0.8f, true},
    {"listening", 0.25f, 0.5f, 0.35f, 0, 0, 1.2f, 0.18f, 1.0f, false},
    {"ambient", 0, 1.4f, 0.22f, 2.0f, 0.13f, 1.8f, 0.16f, 1.0f, true},
    [LCD_FACE_RINGING] = {"ringing", 0.60f, 2.2f, 3.0f, 0, 0, 4.4f, 3.0f, 0.75f, false},
    [LCD_FACE_DIALING] = {"dialing", 0.25f, 0.8f, 0.6f, 0, 0, 2.2f, 0.4f, 1.0f, false},
    [LCD_FACE_OFFLINE] = {"offline", 0, 0.8f, 0.25f, 0, 0, 2.2f, 0.15f, 1.0f, true},
    [LCD_FACE_ERROR] = {"error", -0.10f, 0.4f, 0.3f, 2.4f, 2.4f, 0, 0, 0.06f, false},
};
_Static_assert(sizeof(manners) / sizeof(manners[0]) == LCD_FACE_MANNERS, "every manner");

static int index_of(const char *name) { return (int)lcd_face_resolve(name); }

static const manner_t *manner_of(int mood)
{
    /* The table follows the order of the poses; the first one is the fallback. */
    const size_t count = sizeof(manners) / sizeof(manners[0]);
    return &manners[mood >= 0 && (size_t)mood < count ? (size_t)mood : 0U];
}

static uint32_t rnd(lcd_face_life_t *f)
{
    uint32_t x = f->random;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return f->random = x;
}
static float chance(lcd_face_life_t *f) { return (float)(rnd(f) % 1000U) / 1000.0f; }
static float between(lcd_face_life_t *f, float a, float b) { return a + (b - a) * chance(f); }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float toward(float from, float to, float dt, float tau) { return from + (to - from) * (1.0f - expf(-dt / tau)); }
static float ramp(float t, float a, float b)
{
    const float x = clampf((t - a) / (b - a), 0, 1);
    return x * x * (3.0f - 2.0f * x);
}
/* Up over `rise`, held, down over `fall`. */
static float pulse(float t, float at, float rise, float hold, float fall)
{
    return ramp(t, at, at + rise) * (1.0f - ramp(t, at + rise + hold, at + rise + hold + fall));
}

static void spring(float *value, float *speed, float to, float dt_s, float hz, float damping)
{
    const float w = PI2 * hz;
    /* Two half steps keep it stable at 25 frames a second; a frame that comes late is
     * taken in steps of no more than 20 ms, or the spring would swing ever wider. */
    const int steps = dt_s > 0.04f ? (int)ceilf(dt_s / 0.02f) : 2;
    const float h = dt_s / (float)steps;
    for (int i = 0; i < steps; ++i) {
        *speed += (-2.0f * damping * w * *speed - w * w * (*value - to)) * h;
        *value += *speed * h;
    }
}

void lcd_face_life_start(lcd_face_life_t *f, int64_t now)
{
    memset(f, 0, sizeof(*f));
    f->random = (uint32_t)now * 2654435761U | 1U;
    f->now = f->calm_since = now;
    f->mood = 0;
    f->lid[0] = f->lid[1] = f->lid_to[0] = f->lid_to[1] = 1.0f;
    f->blink_next = now + 1800;
    f->look_next = now + 900;
    f->act_next = now + 9000;
    f->override_mood = LCD_FACE_MOOD_NONE;
    f->loud_ref = 2500.0f;
    f->heard_ref = 900.0f;
    f->wide = f->pupil = 1.0f;
}

static void blink(lcd_face_life_t *f, int64_t now, uint8_t count, bool slow)
{
    f->blink_at = now;
    f->blink_left = count;
    f->blink_slow = slow;
    /* The next one of its own comes after a while, not on top of this one. */
    const int64_t calm = slow ? 3200 : 2000;
    if (f->blink_next < now + calm) f->blink_next = now + calm;
}

static void act(lcd_face_life_t *f, act_t what, int64_t now)
{
    f->act = (uint8_t)what;
    f->act_at = now;
    f->act_level = 1;
    f->beat = 0;
    /* An act moves the lids itself; no blink of its own falls into it. */
    if (f->blink_next < now + 1500) f->blink_next = now + 1500;
}

static void show(lcd_face_life_t *f, const char *name, int64_t until)
{
    f->override_mood = index_of(name);
    f->override_until = until;
}

static bool talking(const lcd_face_life_t *f) { return f->phase != XIAOTAI_TALK_IDLE; }

void lcd_face_life_mood(lcd_face_life_t *f, int mood, uint8_t phase, uint8_t level, int64_t now)
{
    const bool changed = mood != f->mood || phase != f->phase;
    f->level = level;
    if (!changed) return;
    const bool slept = !strcmp(manner_of(f->mood)->name, "sleepy");
    f->mood = mood;
    f->phase = phase;
    f->mood_at = f->calm_since = now;
    f->look_next = now;
    if (f->act && f->act < ACT_COUNT) f->act = ACT_NONE;
    f->act_next = now + (int64_t)between(f, 8000, 15000);
    /* The lids cover the change, and what enters arrives with a jump. */
    blink(f, now, 1, false);
    if (slept && strcmp(manner_of(mood)->name, "sleepy")) act(f, ACT_WAKE, now);
    f->squash_v -= manner_of(mood)->pop * 9.0f;
}

/* ------------------------------------------------------------------ looking */

static void choose_look(lcd_face_life_t *f, int64_t now)
{
    const float dice = chance(f);
    float dwell = between(f, 900, 3200);
    if (f->phase == XIAOTAI_TALK_LISTENING) {
        f->aim_x = between(f, -2.5f, 2.5f);
        f->aim_y = between(f, -2.0f, 1.0f);
        dwell = between(f, 1200, 2600);
    } else if (f->phase == XIAOTAI_TALK_THINKING) {
        /* Up there somewhere; now and then across. */
        f->aim_x = dice > 0.62f ? between(f, -GAZE_X * 1.5f, -GAZE_X) : between(f, -3, 3);
        f->aim_y = between(f, -3, 2);
        dwell = between(f, 800, 1700);
    } else if (f->phase == XIAOTAI_TALK_SPEAKING) {
        /* To the listener, with a glance away now and then. */
        const bool away = dice > 0.78f;
        f->aim_x = away ? between(f, -10, 10) : between(f, -2, 2);
        f->aim_y = away ? between(f, -5, 2) : between(f, -1, 1);
        dwell = away ? between(f, 350, 700) : between(f, 1400, 3000);
    } else {
        /* Mostly on the one in front of it, and long; a glance aside comes back. */
        const bool dreams = !strcmp(manner_of(f->mood)->name, "ambient");
        const bool home = fabsf(f->aim_x) < 2.5f && fabsf(f->aim_y - HOME_Y * 0.8f) < 2.5f;
        if (!home || dice < (dreams ? 0.45f : 0.62f)) {
            f->aim_x = between(f, -1.5f, 1.5f);
            f->aim_y = HOME_Y + between(f, -1.0f, 1.0f);
            dwell = dreams ? between(f, 1800, 4200) : between(f, 2400, 5600);
        } else if (dice < (dreams ? 0.86f : 0.90f)) {
            f->aim_x = (chance(f) < 0.5f ? -1.0f : 1.0f) * between(f, 6, dreams ? 12 : 10);
            f->aim_y = between(f, -4, 2);
            dwell = between(f, 700, 1500) + (dreams ? 700 : 0);
            if (chance(f) < 0.3f) blink(f, now, 1, false);
        } else {
            f->aim_x = between(f, -4, 4);
            f->aim_y = between(f, 3, 5);
            dwell = between(f, 700, 1300);
        }
    }
    f->aim_x = clampf(f->aim_x * 0.8f, -GAZE_X, GAZE_X);
    f->aim_y = clampf(f->aim_y * 0.8f, -GAZE_Y, GAZE_Y);
    f->look_next = now + (int64_t)dwell;
}

static void look(lcd_face_life_t *f, int64_t now, float dt, const lcd_face_senses_t *in)
{
    f->follow = in->down;
    if (in->down) {
        f->aim_x = clampf((float)(in->x - 120) * 0.16f, -GAZE_X - 2, GAZE_X + 2);
        f->aim_y = clampf((float)(in->y - 62) * 0.13f, -GAZE_Y - 2, GAZE_Y + 2);
        f->look_next = now + 900;
    } else if (now >= f->look_next) {
        choose_look(f, now);
    }
    /* Eyes jump: most of the way within a few frames; at rest a little softer, dreaming slowly. */
    const bool idle = f->phase == XIAOTAI_TALK_IDLE;
    const float tau = in->down ? 55.0f : !idle ? 48.0f : !strcmp(manner_of(f->mood)->name, "ambient") ? 220.0f : 75.0f;
    f->gaze_x = toward(f->gaze_x, f->aim_x, dt, tau);
    f->gaze_y = toward(f->gaze_y, f->aim_y, dt, tau);
    /* Its eyes on you light up a little. */
    const bool on_you = idle && !in->down && fabsf(f->gaze_x) < 3.0f && fabsf(f->gaze_y - HOME_Y * 0.8f) < 3.0f;
    f->attend = toward(f->attend, on_you ? 1.0f : 0.0f, dt, on_you ? 700.0f : 250.0f);
}

/* ----------------------------------------------------------------- blinking */

static float blink_lid(lcd_face_life_t *f, int64_t now)
{
    if (!f->blink_left) return 1.0f;
    const float stretch = f->blink_slow ? 2.6f : 1.0f;
    const float t = (float)(now - f->blink_at) / stretch;
    if (t < 0) return 1.0f;
    if (t < 70) return 1.0f - ramp(t, 0, 70);
    if (t < 105) return 0;
    if (t < 235) return ramp(t, 105, 235) * 1.05f;
    if (--f->blink_left) f->blink_at = now + 60;
    return 1.0f;
}

/* ------------------------------------------------------------------- finger */

static int eye_at(int x, int y)
{
    for (int eye = 0; eye < 2; ++eye) {
        const int cx = eye ? 180 : 60;
        if (x > cx - 40 && x < cx + 40 && y > 26 && y < 90) return eye;
    }
    return -1;
}

/* A tap answers where it lands; taps that follow one another turn into play,
 * and too many make it dizzy. */
static void poke(lcd_face_life_t *f, int64_t now, int x, int y)
{
    f->pokes = now - f->poke_at < POKE_MS ? (uint8_t)(f->pokes + 1U) : 1U;
    f->poke_at = now;
    f->squash_v += 4.0f;
    const int eye = eye_at(x, y);
    if (eye >= 0) {
        f->lid_to[eye] = 0;
        f->wince_at = now;
    }
    const uint8_t pokes = f->pokes;
    if (pokes >= 6) {
        act(f, ACT_DIZZY, now);
        show(f, "confused", now + 1600);
        f->pokes = 0;
    } else if (pokes >= 2) {
        act(f, ACT_WAG, now);
        f->act_level = (uint8_t)(pokes - 1U);
        if (pokes >= 3) show(f, "happy", now + 1300 + 150 * pokes);
    } else if (eye >= 0) {
        act(f, ACT_FLINCH, now);
    } else if (y >= 80 && x > 70 && x < 170) {
        act(f, ACT_LICK, now);
    } else if (x > 90 && x < 150) {
        act(f, ACT_BOOP, now);
    } else {
        act(f, ACT_TURN, now);
    }
    f->act_x = (int16_t)x;
    f->act_y = (int16_t)y;
    f->act_side = eye >= 0 ? (eye ? 1.0f : -1.0f) : x < 120 ? -1.0f : 1.0f;
}

static void touch(lcd_face_life_t *f, int64_t now, float dt, const lcd_face_senses_t *in)
{
    const bool on_face = in->x > -10 && in->x < 250 && in->y > -16 && in->y < 140;
    if (in->down && !f->down) {
        f->down = true;
        f->petting = f->pet_done = false;
        f->down_at = f->touched_at = now;
        f->down_x = f->last_x = in->x;
        f->down_y = f->last_y = in->y;
        f->path = 0;
        if (on_face) f->squash_to = 0.07f;
    } else if (in->down) {
        f->path += fabsf((float)(in->x - f->last_x)) + fabsf((float)(in->y - f->last_y));
        f->last_x = in->x;
        f->last_y = in->y;
        f->touched_at = now;
        const bool stays = fabsf((float)(in->x - f->down_x)) < 60 && fabsf((float)(in->y - f->down_y)) < 60;
        if (!f->petting && on_face && stays && (now - f->down_at > HOLD_MS || f->path > 110)) {
            f->petting = true;
            f->pokes = 0;
            f->lean = f->stroke = 0;
            act(f, ACT_PET, now);
        }
        if (f->petting) {
            show(f, "happy", now + 400);
            /* It leans into the hand, and goes a little with a stroking one. */
            f->lean = toward(f->lean, clampf((float)(in->x - 120) / 90.0f, -1.0f, 1.0f), dt, 300.0f);
            f->stroke = toward(f->stroke, clampf((float)(in->x - f->down_x) * 0.05f, -3.0f, 3.0f), dt, 180.0f);
        }
    } else if (f->down) {
        f->down = false;
        f->squash_to = 0;
        if (f->petting) {
            f->pet_done = true;
            act(f, ACT_MORE, now);
            f->act_side = f->lean < 0 ? -1.0f : 1.0f;
        } else if (f->path < 24 && now - f->down_at < 450) {
            if (f->down_x > -10 && f->down_x < 250 && f->down_y > -16 && f->down_y < 140) poke(f, now, f->down_x, f->down_y);
        }
        f->petting = false;
    }
    if (in->down) f->calm_since = now;
    if (f->wince_at && now - f->wince_at > WINCE_MS) {
        f->wince_at = 0;
        f->lid_to[0] = f->lid_to[1] = 1.0f;
    }
}

bool lcd_face_life_stroked(const lcd_face_life_t *f)
{
    return f && (f->petting || (f->pet_done && f->now - f->touched_at < 120));
}

/* ------------------------------------------------------------------- acting */

static void start_act(lcd_face_life_t *f, int64_t now)
{
    /* Commoner ones are listed more often. Awake it waits for you; left alone
     * a while it daydreams. */
    static const uint8_t awake[] = {ACT_GAZE, ACT_GAZE, ACT_TILT, ACT_TILT, ACT_WAG, ACT_PERK};
    static const uint8_t dreaming[] = {ACT_SETTLE, ACT_SETTLE, ACT_PERK, ACT_YAWN, ACT_GAZE, ACT_TILT};
    const bool dreams = !strcmp(manner_of(f->mood)->name, "ambient");
    const uint8_t *pool = dreams ? dreaming : awake;
    const size_t count = dreams ? sizeof(dreaming) : sizeof(awake);
    uint8_t what;
    do what = pool[rnd(f) % count]; while (what == f->last_act);
    f->last_act = what;
    act(f, (act_t)what, now);
    f->act_side = chance(f) < 0.5f ? -1.0f : 1.0f;
    if (what == ACT_TILT && chance(f) < 0.45f) f->act_level = 2;
    f->act_next = now + (int64_t)(dreams ? between(f, 10000, 20000) : between(f, 7000, 15000));
}

/* Its eyes on you while the act goes on. */
static void hold_gaze(lcd_face_life_t *f, int64_t now, float x, float y)
{
    f->aim_x = clampf(x, -GAZE_X, GAZE_X);
    f->aim_y = clampf(y, -GAZE_Y, GAZE_Y);
    f->look_next = now + 500;
}

/* What the current act adds; clears it when it is over. */
static void play_act(lcd_face_life_t *f, int64_t now, lcd_face_frame_t *o, float lids[2])
{
    const float t = (float)(now - f->act_at), s = f->act_side;
    float over = 1400;
    switch (f->act) {
    case ACT_GAZE: {
        const float p = pulse(t, 0, 450, 2300, 600);
        hold_gaze(f, now, 0, HOME_Y - 1.0f);
        o->pupil += 0.10f * p;
        o->shine += 0.75f * p;
        o->rise -= 1.6f * p;
        o->squash -= 0.035f * p;
        if (!f->beat && t > 1350) {
            f->beat = 1;
            blink(f, now, 1, true);
        }
        o->smile += 0.40f * pulse(t, 1750, 350, 800, 600);
        over = 3500;
        break;
    }
    case ACT_TILT: {
        const float one = pulse(t, 0, 300, 1100, 350);
        const float two = f->act_level > 1 ? pulse(t, 1650, 300, 900, 380) : 0;
        hold_gaze(f, now, 0, HOME_Y);
        o->tilt += 5.5f * s * (one - two);
        o->sway += 1.4f * s * (one - two);
        o->squash -= 0.05f * (one + two);
        o->pupil += 0.07f * (one + two);
        o->shine += 0.5f * (one + two);
        over = f->act_level > 1 ? 3300 : 1800;
        break;
    }
    case ACT_WAG: {
        const float k = (float)f->act_level;
        const float hold = 1000.0f + 250.0f * k;
        const float e = pulse(t, 0, 220, hold, 450);
        const float w = PI2 * (2.4f + 0.25f * k) * t / 1000.0f;
        hold_gaze(f, now, 0, HOME_Y);
        o->sway += (1.8f + 0.7f * k) * e * sinf(w);
        o->tilt += (0.9f + 0.4f * k) * e * sinf(w + 0.8f);
        o->rise -= (0.5f + 0.35f * k) * e * fabsf(sinf(w));
        o->smile += 0.55f * e;
        o->shine += 0.45f * e;
        o->blush += (0.15f + 0.1f * k) * e;
        /* Glad and a little out of breath. */
        const float pant = e * clampf(0.70f + 0.10f * k, 0, 1);
        o->mouth_open += pant * (0.40f + 0.06f * sinf(w * 1.6f));
        o->lick += 0.50f * pant;
        over = hold + 700;
        break;
    }
    case ACT_PERK: {
        const float alert = pulse(t, 0, 110, 1050, 350), back = t > 1250 ? 1.0f : 0.0f;
        hold_gaze(f, now, back > 0 ? 0 : s * 10.0f, back > 0 ? HOME_Y : -2.5f);
        o->squash -= 0.07f * alert;
        o->pupil += 0.06f * alert;
        o->rise -= 1.4f * alert;
        o->sway += 1.2f * s * alert;
        if (!f->beat && back > 0) {
            f->beat = 1;
            blink(f, now, 1, false);
        }
        const float wonder = pulse(t, 1450, 260, 600, 320);
        o->tilt += 3.5f * s * wonder;
        o->shine += 0.4f * wonder;
        over = 2800;
        break;
    }
    case ACT_YAWN: {
        const float p = pulse(t, 0, 500, 900, 400);
        lids[0] *= 1.0f - 0.92f * p;
        lids[1] *= 1.0f - 0.92f * p;
        o->mouth_open += 0.95f * p;
        o->rise -= 3.0f * p;
        o->squash -= 0.10f * p;
        o->sway += 1.6f * sinf(t * 0.030f) * pulse(t, 1750, 100, 250, 200);
        over = 2400;
        break;
    }
    case ACT_SETTLE: {
        const float in = pulse(t, 0, 900, 150, 900), rest = pulse(t, 1000, 900, 1700, 900);
        o->rise += -2.0f * in + 1.6f * rest;
        o->squash += -0.05f * in + 0.03f * rest;
        lids[0] *= 1.0f - 0.28f * rest;
        lids[1] *= 1.0f - 0.28f * rest;
        o->smile += 0.2f * rest;
        if (!f->beat && t > 2300) {
            f->beat = 1;
            blink(f, now, 1, true);
        }
        over = 4600;
        break;
    }
    case ACT_BOOP: {
        /* Squeezed shut, pushed back; then open and bright, on you. */
        const float squeeze = pulse(t, 0, 60, 220, 260), pop = pulse(t, 400, 120, 420, 450);
        o->smile += squeeze + 0.30f * pop;
        o->squash += 0.16f * squeeze - 0.05f * pop;
        o->rise += 2.6f * squeeze - 1.4f * pop;
        o->shine += 0.9f * pop;
        o->pupil += 0.08f * pop;
        if (t > 250) hold_gaze(f, now, 0, HOME_Y);
        over = 1350;
        break;
    }
    case ACT_FLINCH: {
        /* The tapped eye shuts (see poke), the other squints, the head pulls away; then it looks at the finger. */
        const float p = pulse(t, 0, 60, 200, 380);
        lids[s > 0 ? 0 : 1] *= 1.0f - 0.35f * p;
        o->sway -= 3.2f * s * p;
        o->tilt -= 2.0f * s * p;
        o->squash += 0.08f * p;
        if (t > 450) hold_gaze(f, now, ((float)f->act_x - 120.0f) * 0.10f, ((float)f->act_y - 62.0f) * 0.10f);
        o->pupil += 0.05f * pulse(t, 450, 150, 500, 300);
        over = 1300;
        break;
    }
    case ACT_LICK: {
        const float near = pulse(t, 0, 160, 750, 400);
        hold_gaze(f, now, ((float)f->act_x - 120.0f) * 0.08f, 5.0f * near);
        o->rise += 2.0f * near;
        o->mouth_open += 0.30f * pulse(t, 60, 120, 800, 300);
        o->lick += pulse(t, 120, 110, 170, 150) + 0.85f * pulse(t, 620, 110, 150, 200);
        o->smile += 0.6f * near;
        o->blush += 0.2f * near;
        over = 1500;
        break;
    }
    case ACT_TURN: {
        const float p = pulse(t, 60, 260, 800, 380);
        hold_gaze(f, now, ((float)f->act_x - 120.0f) * 0.12f, ((float)f->act_y - 62.0f) * 0.10f);
        o->tilt += 4.0f * s * p;
        o->sway += 1.5f * s * p;
        o->squash -= 0.04f * p;
        o->pupil += 0.06f * p;
        o->shine += 0.5f * p;
        over = 1500;
        break;
    }
    case ACT_DIZZY: {
        const float p = 1.0f - ramp(t, 1150, 1550);
        hold_gaze(f, now, 12.0f * cosf(t * 0.012f) * p, 7.0f * sinf(t * 0.012f) * p);
        o->tilt += 3.5f * sinf(t * 0.006f) * p;
        if (t >= 1550) {
            act(f, ACT_SHAKE, now);
            return;
        }
        over = 1600;
        break;
    }
    case ACT_SHAKE: {
        /* As a dog shakes off water: fast, dying away, eyes shut. */
        const float d = ramp(t, 0, 80) * (1.0f - ramp(t, 150, 850)), w = PI2 * 5.5f * t / 1000.0f;
        o->sway += 5.0f * d * sinf(w);
        o->tilt += 2.4f * d * sinf(w + 0.6f);
        lids[0] *= 1.0f - 0.75f * pulse(t, 0, 60, 550, 180);
        lids[1] *= 1.0f - 0.75f * pulse(t, 0, 60, 550, 180);
        over = 1000;
        break;
    }
    case ACT_PET: {
        /* As long as the hand is there. */
        const float in = ramp(t, 0, 400), content = ramp(t, 1400, 2400);
        o->tilt += 3.5f * f->lean * in;
        o->sway += f->stroke * in + 1.4f * content * sinf(PI2 * 1.1f * t / 1000.0f);
        o->rise += 1.2f * in;
        o->blush += 0.3f * in;
        over = f->petting ? t + 1.0f : 0;
        break;
    }
    case ACT_MORE: {
        const float p = pulse(t, 0, 350, 1500, 600);
        hold_gaze(f, now, 0, HOME_Y - 1.5f);
        o->pupil += 0.12f * p;
        o->shine += p;
        o->rise -= 2.0f * p;
        o->squash -= 0.05f * p;
        o->tilt += 3.0f * s * pulse(t, 500, 300, 700, 400);
        o->smile += 0.25f * p;
        o->blush += 0.3f * (1.0f - ramp(t, 0, 1200));
        over = 2500;
        break;
    }
    case ACT_WAKE: {
        /* Starts up, shakes itself awake. */
        const float p = pulse(t, 0, 90, 260, 260);
        o->squash -= 0.22f * p;
        o->rise -= 5.0f * p;
        o->sway += 3.0f * sinf(t * 0.040f) * pulse(t, 420, 80, 240, 200);
        over = 1000;
        break;
    }
    default: return;
    }
    if (t < over) return;
    f->act = ACT_NONE;
    f->calm_since = now;
}

/* -------------------------------------------------------------------- sound */

/* The opening of the mouth from the sound that is played, against the loudest
 * of late: quiet volumes open it as far as loud ones. */
static void sound(lcd_face_life_t *f, int64_t now, float dt, const lcd_face_senses_t *in, lcd_face_frame_t *o)
{
    float level = 0;
    if (in->hears && in->playout > 40U) {
        f->sound_at = now;
        f->loud_ref = f->loud_ref * (1.0f - 0.0006f * dt);
        if (in->playout > f->loud_ref) f->loud_ref = in->playout;
        if (f->loud_ref < 300.0f) f->loud_ref = 300.0f;
        level = clampf(((float)in->playout / f->loud_ref - 0.06f) * 1.25f, 0, 1);
        level = sqrtf(level);
    } else if (!in->hears && f->phase == XIAOTAI_TALK_SPEAKING) {
        /* Nothing measures the sound here: an even movement, as before. */
        level = 0.35f + 0.35f * sinf((float)(now % 100000) * 0.0063f);
    }
    f->mouth = toward(f->mouth, level, dt, level > f->mouth ? 32.0f : 85.0f);
    if (f->mouth < 0.01f) f->mouth = 0;
    /* Vowels differ in width too; a slow wander keeps it from pumping. */
    f->wide = toward(f->wide, 1.0f + 0.16f * sinf((float)(now % 100000) * 0.0041f) * f->mouth, dt, 90.0f);
    o->mouth_open += f->mouth;
    o->mouth_wide *= f->wide;
    /* The head nods along with the stresses. */
    o->rise -= 1.8f * f->mouth;

    float heard = 0;
    if (in->hears && f->phase == XIAOTAI_TALK_LISTENING) {
        /* A voice, not what the room sounds like all the time. */
        const float level = (float)in->capture;
        f->heard_floor = f->heard_floor > 0 ? toward(f->heard_floor, level, dt, level < f->heard_floor ? 260.0f : 9000.0f) : level;
        const float voice = level - f->heard_floor * 1.7f - 30.0f;
        f->heard_ref = f->heard_ref * (1.0f - 0.0004f * dt);
        if (voice > f->heard_ref) f->heard_ref = voice;
        if (f->heard_ref < 320.0f) f->heard_ref = 320.0f;
        heard = clampf(voice / f->heard_ref * 1.1f - 0.06f, 0, 1);
    } else if (f->phase == XIAOTAI_TALK_LISTENING) {
        heard = (float)f->level / 3.0f;
    }
    f->heard = toward(f->heard, heard, dt, heard > f->heard ? 45.0f : 180.0f);
    /* It shows that it listens with its whole face: the irises light up, the
     * eyes widen and the brows lift with the voice, and where the speaker
     * pauses it nods. */
    const bool attends = f->phase == XIAOTAI_TALK_LISTENING;
    const bool voice = attends && f->heard > 0.34f;
    if (voice && (!f->voice_at || now - f->voice_at > 700)) f->brow_v += 34.0f;
    if (voice) {
        f->voice_at = now;
        f->nod_due = true;
    } else if (attends && f->nod_due && now - f->voice_at > 620) {
        f->nod_due = false;
        f->rise_v += 130.0f;
        blink(f, now, 1, false);
    }
    if (!attends) f->voice_at = 0, f->nod_due = false;
    f->ring = toward(f->ring, attends ? 0.46f + 0.54f * f->heard : 0, dt, attends ? 90.0f : 220.0f);
    o->listen = f->ring;
    o->brow += 2.4f * f->heard;
    o->squash -= 0.06f * f->heard;
    o->rise -= 1.6f * f->heard;
}

/* -------------------------------------------------------------------- frame */

int lcd_face_life_step(lcd_face_life_t *f, int64_t now, const lcd_face_senses_t *in, lcd_face_frame_t *out)
{
    float dt = (float)(now - f->now);
    if (dt < 0) dt = 0;
    if (dt > 160) dt = 160;
    f->now = now;
    /* Until the end of the step its pupil is what the acts add to it. */
    *out = (lcd_face_frame_t){.mouth_wide = 1.0f};
    touch(f, now, dt, in);

    const bool overridden = f->override_mood != LCD_FACE_MOOD_NONE && now < f->override_until;
    if (!overridden) f->override_mood = LCD_FACE_MOOD_NONE;
    const int mood = overridden ? f->override_mood : f->mood;
    const manner_t *m = manner_of(mood);

    float lids[2] = {1.0f, 1.0f};
    if (!f->act && !in->down && !talking(f) && manner_of(f->mood)->rests && now - f->calm_since > CALM_MS && now >= f->act_next)
        start_act(f, now);
    play_act(f, now, out, lids);
    look(f, now, dt, in);

    /* Its own manner: strong when it comes, then what lingers. */
    const float age = (float)(now - (overridden ? f->act_at : f->mood_at)) / 1000.0f;
    /* A hand that pets it calms what the glad expression would do. */
    const float energy = (m->linger + (1.0f - m->linger) * (1.0f - ramp(age, 1.2f, 2.6f))) * (f->act == ACT_PET ? 0.25f : 1.0f);
    const float s = (float)(now % 600000) / 1000.0f;
    out->slow = (lcd_face_drift_t){.rise = 1.2f * sinf(PI2 * s / 4.3f), .squash = 0.012f * sinf(PI2 * s / 4.3f + 1.2f)};
    if (m->bounce_hz > 0) *(m->bounce_hz < SLOW_HZ ? &out->slow.rise : &out->rise) += m->bounce * energy * sinf(PI2 * m->bounce_hz * s);
    if (m->shake_hz > 0) *(m->shake_hz < SLOW_HZ ? &out->slow.sway : &out->sway) += m->shake * energy * sinf(PI2 * m->shake_hz * s);
    if (m->rock_hz > 0) *(m->rock_hz < SLOW_HZ ? &out->slow.tilt : &out->tilt) += m->rock * energy * sinf(PI2 * m->rock_hz * s + 0.7f);

    if (now >= f->blink_next) {
        const float dice = chance(f);
        blink(f, now, dice > 0.84f ? 2 : 1, dice < 0.10f || !strcmp(m->name, "sleepy"));
        f->blink_next = now + (int64_t)(talking(f) ? between(f, 1700, 4200) : between(f, 2200, 5600));
    }
    const float closing = blink_lid(f, now);
    for (int i = 0; i < 2; ++i) {
        f->lid[i] = toward(f->lid[i], f->lid_to[i], dt, f->lid_to[i] < f->lid[i] ? 28.0f : 90.0f);
        out->open[i] = clampf(lids[i], 0.0f, 1.2f) * f->lid[i] * closing;
    }
    /* Closing lids widen the eyes a little. */
    out->squash += 0.05f * (1.0f - clampf(closing, 0, 1));
    if (!strcmp(m->name, "sleepy")) {
        /* Nods off, and starts up again. */
        const float nod = fmodf(s, 7.5f);
        const float p = pulse(nod, 2.6f, 2.2f, 0.5f, 0.18f);
        out->rise += 7.0f * p;
        out->open[0] *= 1.0f - 0.75f * p;
        out->open[1] *= 1.0f - 0.75f * p;
    }

    sound(f, now, dt, in, out);

    const float dts = dt / 1000.0f;
    spring(&f->squash, &f->squash_v, f->squash_to, dts, 3.4f, 0.34f);
    spring(&f->rise, &f->rise_v, f->rise_to, dts, 2.6f, 0.5f);
    spring(&f->brow, &f->brow_v, 0, dts, 2.4f, 0.55f);
    out->rise += f->rise;
    out->brow += f->brow;
    out->squash = clampf(out->squash + f->squash, -0.35f, 0.40f);
    out->gaze_x = f->gaze_x;
    out->gaze_y = f->gaze_y;
    out->rise = clampf(out->rise, -14.0f, 80.0f);
    out->sway = clampf(out->sway, -10.0f, 10.0f);
    out->tilt = clampf(out->tilt, -7.0f, 7.0f);
    out->mouth_open = clampf(out->mouth_open, 0, 1);
    f->pupil = toward(f->pupil, (1.0f + 0.07f * f->heard) * (in->down ? 1.08f : 1.0f) + out->pupil + 0.03f * f->attend, dt, 120.0f);
    out->pupil = f->pupil;
    out->shine = clampf(out->shine + 0.25f * f->attend, 0, 1);
    out->smile = clampf(out->smile, 0, 1);
    out->lick = clampf(out->lick, 0, 1);
    out->blush = clampf(out->blush, 0, 1);
    const float shade = overridden ? 0 : !strcmp(m->name, "sleepy") ? 0.35f : !strcmp(m->name, "offline") ? 0.25f : 0;
    f->shade = toward(f->shade, shade, dt, 600.0f);
    out->shade = f->shade;
    return overridden ? f->override_mood : LCD_FACE_MOOD_NONE;
}
