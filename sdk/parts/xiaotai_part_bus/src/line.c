// SPDX-License-Identifier: MIT
/* Lines on chip pins and levels on PWM outputs or lines: polarity, argument
 * checks and duty arithmetic. The pin and PWM work is in bus_io. */
#include "xiaotai/parts/bus.h"

#include "bus_io.h"
#include "xiaotai/port/mem.h"
#include "xiaotai/port/os.h"

#define PERCENT_MAX 100U
#define PWM_BITS_MAX 20U

/* ---------------------------------------------------------------- pin lines */

/* A pin line carries its pin and polarity in self, so making one allocates
 * nothing: bit 0 is active_low, the bits above are the pin number. */
static void *pin_self(int pin, bool active_low)
{
    return (void *)(((uintptr_t)(unsigned)pin << 1) | (active_low ? 1U : 0U));
}

static int pin_of(void *self)
{
    return (int)((uintptr_t)self >> 1);
}

static bool active_low_of(void *self)
{
    return ((uintptr_t)self & 1U) != 0;
}

static xiaotai_err_t pin_line_set(void *self, bool active)
{
    return xiaotai_bus_io_pin_set(pin_of(self), active != active_low_of(self));
}

static xiaotai_err_t pin_line_get(void *self, bool *active)
{
    if (!active) return XIAOTAI_ERR_INVALID_ARG;
    bool level = false;
    xiaotai_err_t err = xiaotai_bus_io_pin_get(pin_of(self), &level);
    *active = err == XIAOTAI_OK && level != active_low_of(self);
    return err;
}

/* An input line refuses to be driven instead of ignoring it, so a board that
 * wires an input where an output belongs fails at its first use. */
static xiaotai_err_t input_line_set(void *self, bool active)
{
    (void)self;
    (void)active;
    return XIAOTAI_ERR_NOT_SUPPORTED;
}

static xiaotai_err_t make_pin_line(const xiaotai_gpio_config_t *config, bool output, xiaotai_line_t *line)
{
    /* The line stays "not connected" unless the pin was set up. */
    if (line) *line = (xiaotai_line_t){0};
    if (!config || !line || config->pin < 0) return XIAOTAI_ERR_INVALID_ARG;
    const bool level = output && (config->initially_active != config->active_low);
    xiaotai_err_t err = xiaotai_bus_io_pin_setup(config, output, level);
    if (err != XIAOTAI_OK) return err;
    *line = (xiaotai_line_t){
        .set = output ? pin_line_set : input_line_set,
        .get = pin_line_get,
        .self = pin_self(config->pin, config->active_low),
    };
    return XIAOTAI_OK;
}

xiaotai_err_t xiaotai_line_gpio_output(const xiaotai_gpio_config_t *config, xiaotai_line_t *line)
{
    return make_pin_line(config, true, line);
}

xiaotai_err_t xiaotai_line_gpio_input(const xiaotai_gpio_config_t *config, xiaotai_line_t *line)
{
    return make_pin_line(config, false, line);
}

/* ------------------------------------------------------- soft-start lines */

#define SOFT_START_BITS 8U
#define SOFT_START_STEP_MS 2U

typedef struct {
    xiaotai_soft_start_config_t config;
    bool on;
} soft_start_t;

static xiaotai_err_t soft_start_set(void *self, bool active)
{
    soft_start_t *s = self;
    const xiaotai_gpio_config_t *gpio = &s->config.gpio;
    if (!active || s->config.ramp_ms == 0) {
        const xiaotai_err_t err = xiaotai_bus_io_pin_set(gpio->pin, active != gpio->active_low);
        if (err == XIAOTAI_OK) s->on = active;
        return err;
    }
    if (s->on) return XIAOTAI_OK;
    const xiaotai_pwm_config_t pwm = {gpio->pin, s->config.timer, s->config.channel, s->config.hz,
                                      SOFT_START_BITS, gpio->active_low};
    const uint32_t full = (1UL << SOFT_START_BITS) - 1U;
    xiaotai_err_t err = xiaotai_bus_io_pwm_setup(&pwm, 0);
    const uint32_t steps = s->config.ramp_ms / SOFT_START_STEP_MS ? s->config.ramp_ms / SOFT_START_STEP_MS : 1U;
    for (uint32_t i = 1; err == XIAOTAI_OK && i <= steps; ++i) {
        err = xiaotai_bus_io_pwm_set(pwm.channel, full * i / steps);
        xiaotai_delay_ms(SOFT_START_STEP_MS);
    }
    /* The pin returns to the GPIO matrix at the active level before the PWM
     * channel stops, so the rail never sees an inactive gap; after a failed
     * ramp it goes back to inactive. */
    const bool on = err == XIAOTAI_OK;
    const xiaotai_err_t pin = xiaotai_bus_io_pin_setup(gpio, true, on != gpio->active_low);
    const xiaotai_err_t stop = xiaotai_bus_io_pwm_stop(pwm.channel);
    if (err == XIAOTAI_OK) err = pin != XIAOTAI_OK ? pin : stop;
    s->on = err == XIAOTAI_OK;
    return err;
}

static xiaotai_err_t soft_start_get(void *self, bool *active)
{
    if (!active) return XIAOTAI_ERR_INVALID_ARG;
    *active = ((const soft_start_t *)self)->on;
    return XIAOTAI_OK;
}

xiaotai_err_t xiaotai_line_gpio_soft_start(const xiaotai_soft_start_config_t *config, xiaotai_line_t *line)
{
    if (line) *line = (xiaotai_line_t){0};
    if (!config || !line || config->gpio.pin < 0 || (config->ramp_ms && config->hz == 0)) {
        return XIAOTAI_ERR_INVALID_ARG;
    }
    soft_start_t *s = xiaotai_mem_calloc(XIAOTAI_MEM_INTERNAL, 1, sizeof(*s));
    if (!s) return XIAOTAI_ERR_NO_MEM;
    s->config = *config;
    s->config.gpio.initially_active = false;
    const xiaotai_err_t err = xiaotai_bus_io_pin_setup(&s->config.gpio, true, s->config.gpio.active_low);
    if (err != XIAOTAI_OK) {
        xiaotai_mem_free(s);
        return err;
    }
    *line = (xiaotai_line_t){.set = soft_start_set, .get = soft_start_get, .self = s};
    return XIAOTAI_OK;
}

bool xiaotai_gpio_vdd_spi_as_gpio(void)
{
    return xiaotai_bus_io_vdd_spi_as_gpio();
}

/* ------------------------------------------------------------------- levels */

typedef struct {
    uint32_t full;          /* duty at 100 %: 2^bits - 1 */
    xiaotai_pwm_config_t config;
    bool running;
} pwm_level_t;

/* Duty for percent, rounded down as the existing backlights compute it
 * (full * percent / 100). It is the part of the period the output is active,
 * whatever its polarity: the PWM output inverts an active-low one, so 0 %
 * stays inactive all the time instead of all but one count. */
static uint32_t pwm_duty(const pwm_level_t *pwm, uint8_t percent)
{
    return (uint32_t)(((uint64_t)pwm->full * percent) / PERCENT_MAX);
}

static xiaotai_err_t pwm_level_set(void *self, uint8_t percent)
{
    if (percent > PERCENT_MAX) return XIAOTAI_ERR_INVALID_ARG;
    const pwm_level_t *pwm = self;
    return pwm->running ? xiaotai_bus_io_pwm_set(pwm->config.channel, pwm_duty(pwm, percent))
                        : XIAOTAI_ERR_INVALID_STATE;
}

static xiaotai_err_t pwm_enable(void *self, bool active)
{
    pwm_level_t *pwm = self;
    if (pwm->running == active) return XIAOTAI_OK;
    const xiaotai_err_t err = active ? xiaotai_bus_io_pwm_setup(&pwm->config, pwm_duty(pwm, 0))
        : xiaotai_bus_io_pwm_stop(pwm->config.channel);
    if (err == XIAOTAI_OK) pwm->running = active;
    return err;
}

xiaotai_err_t xiaotai_level_pwm_managed(const xiaotai_pwm_config_t *config, xiaotai_level_t *level,
                                         xiaotai_line_t *enable)
{
    if (level) *level = (xiaotai_level_t){0};
    if (enable) *enable = (xiaotai_line_t){0};
    if (!config || !level || !enable || config->pin < 0 || config->hz == 0 || config->resolution_bits == 0 ||
        config->resolution_bits > PWM_BITS_MAX) {
        return XIAOTAI_ERR_INVALID_ARG;
    }
    pwm_level_t *pwm = xiaotai_mem_calloc(XIAOTAI_MEM_INTERNAL, 1, sizeof(*pwm));
    if (!pwm) return XIAOTAI_ERR_NO_MEM;
    pwm->full = (1UL << config->resolution_bits) - 1U;
    pwm->config = *config;
    *level = (xiaotai_level_t){.set = pwm_level_set, .dimmable = true, .self = pwm};
    *enable = (xiaotai_line_t){.set = pwm_enable, .self = pwm};
    return XIAOTAI_OK;
}

xiaotai_err_t xiaotai_level_pwm(const xiaotai_pwm_config_t *config, xiaotai_level_t *level)
{
    xiaotai_line_t enable;
    xiaotai_err_t err = xiaotai_level_pwm_managed(config, level, &enable);
    if (err != XIAOTAI_OK) return err;
    err = xiaotai_line_set(&enable, true);
    if (err != XIAOTAI_OK) {
        xiaotai_mem_free(enable.self);
        *level = (xiaotai_level_t){0};
    }
    return err;
}

static xiaotai_err_t line_level_set(void *self, uint8_t percent)
{
    if (percent > PERCENT_MAX) return XIAOTAI_ERR_INVALID_ARG;
    return xiaotai_line_set(self, percent > 0);
}

void xiaotai_level_from_line(const xiaotai_line_t *line, xiaotai_level_t *level)
{
    if (!level) return;
    /* A NULL or zeroed line gives a level that checks its argument and
     * otherwise does nothing, like the line itself. */
    *level = (xiaotai_level_t){.set = line_level_set, .dimmable = false, .self = (void *)line};
}
