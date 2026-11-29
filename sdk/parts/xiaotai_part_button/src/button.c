// SPDX-License-Identifier: MIT
#include "xiaotai/parts/button.h"
#include "xiaotai/port/log.h"
#include "xiaotai/port/mem.h"
#include "xiaotai/port/os.h"

#define TAG "button"

uint32_t xiaotai_debounce_step(xiaotai_debounce_t *s, bool pressed, uint16_t period_ms, uint16_t debounce_ms)
{
    if (!s) return 0;
    if (!s->initialized) {
        *s = (xiaotai_debounce_t){.initialized = true, .stable = pressed, .candidate = pressed, .armed = !pressed};
        return 0;
    }
    if (s->candidate != pressed) {
        s->candidate = pressed;
        s->held_ms = 0;
    } else if (s->stable != pressed) {
        const uint32_t elapsed = (uint32_t)s->held_ms + period_ms;
        s->held_ms = elapsed > UINT16_MAX ? UINT16_MAX : (uint16_t)elapsed;
    }
    if (s->stable == pressed || s->held_ms < debounce_ms) return 0;
    s->stable = pressed;
    if (!s->armed) {
        /* A momentary button already held at startup has no matching press. */
        if (!pressed) s->armed = true;
        return 0;
    }
    return pressed ? XIAOTAI_INPUT_PRESSED : XIAOTAI_INPUT_RELEASED;
}

typedef struct {
    xiaotai_input_t part;
    xiaotai_line_t line;
    xiaotai_debounce_t debounce;
    uint16_t debounce_ms, release_ms;
    int64_t sampled_us;     /* when the line was read the last time */
    bool open;
} line_button_t;

/* How long the level read now has held since the read before. The polls are
 * meant to come every XIAOTAI_INPUT_POLL_MS, but where they run on the owner
 * task (no poll task: boards without external RAM) they wait behind a busy
 * handler and come 40 to 160 ms apart while a conversation or a call runs.
 * Counting each of those as one period made a press of 100 ms count 20 ms and
 * go unnoticed, and a release take several hundred milliseconds to count, so
 * a double click read as one press. A read on time (less than two periods
 * after the one before) counts one period, as before. */
static uint16_t held_since(line_button_t *button)
{
    const int64_t now = xiaotai_time_us(), then = button->sampled_us;
    button->sampled_us = now;
    const int64_t ms = then && now > then ? (now - then + 500) / 1000 : 0;
    return ms < 2 * XIAOTAI_INPUT_POLL_MS ? XIAOTAI_INPUT_POLL_MS : ms >= 1000 ? 1000U : (uint16_t)ms;
}

static xiaotai_err_t open_button(void *self)
{
    line_button_t *button = self;
    bool pressed = false;
    const xiaotai_err_t err = xiaotai_line_get(&button->line, &pressed);
    button->open = err == XIAOTAI_OK;
    button->sampled_us = xiaotai_time_us();
    if (button->open) {
        const bool contact = button->part.desc.kind == XIAOTAI_INPUT_CONTACT;
        button->debounce = (xiaotai_debounce_t){.initialized = true, .stable = pressed && !contact,
            .candidate = pressed, .armed = !pressed || contact};
    }
    return err;
}

static uint32_t poll_button(void *self)
{
    line_button_t *button = self;
    if (!button->open) return 0;
    const uint16_t elapsed = held_since(button);
    bool pressed = false;
    if (xiaotai_line_get(&button->line, &pressed) != XIAOTAI_OK) {
        /* A missing sample cannot prove that the new level stayed stable. */
        button->debounce.candidate = button->debounce.stable;
        button->debounce.held_ms = 0;
        return 0;
    }
    xiaotai_debounce_t *debounce = &button->debounce;
    /* Down again before the release counted, though it had held past the press debounce. */
    if (debounce->stable && !debounce->candidate && pressed && debounce->held_ms >= button->debounce_ms) {
        XIAOTAI_LOGI(TAG, "%s up %u ms, one press", button->part.desc.role, (unsigned)debounce->held_ms + elapsed);
    }
    return xiaotai_debounce_step(debounce, pressed, elapsed, debounce->stable ? button->release_ms : button->debounce_ms);
}

xiaotai_err_t xiaotai_button_create(const xiaotai_button_config_t *config, const xiaotai_input_t **input)
{
    if (input) *input = NULL;
    if (!config || !input || !config->role || !*config->role || !config->line.get) return XIAOTAI_ERR_INVALID_ARG;
    line_button_t *button = xiaotai_mem_calloc(XIAOTAI_MEM_INTERNAL, 1, sizeof(*button));
    if (!button) return XIAOTAI_ERR_NO_MEM;
    button->line = config->line;
    button->debounce_ms = config->debounce_ms ? config->debounce_ms : XIAOTAI_BUTTON_DEBOUNCE_MS;
    button->release_ms = config->release_ms ? config->release_ms : button->debounce_ms;
    button->part = (xiaotai_input_t){
        .desc = {.kind = config->contact ? XIAOTAI_INPUT_CONTACT : XIAOTAI_INPUT_BUTTON,
                 .role = config->role, .events = XIAOTAI_INPUT_PRESSED | XIAOTAI_INPUT_RELEASED},
        .open = open_button, .poll = poll_button, .self = button};
    *input = &button->part;
    return XIAOTAI_OK;
}
