// SPDX-License-Identifier: MIT
#include "xiaotai/parts/touch_cst816.h"
#include "xiaotai/port/mem.h"

enum {
    CST_ADDRESS = 0x15,
    CST_POINT_REGISTER = 0x02,  /* finger count, X high, X low, Y high, Y low */
    CST_POINT_BYTES = 5,
    CST_AUTO_SLEEP_REGISTER = 0xfe,  /* non-zero: no automatic standby */
};

typedef struct {
    xiaotai_touch_i2c_config_t config;
    bool ready;
} touch_t;

static xiaotai_err_t stop(void *self)
{
    touch_t *t = self;
    t->ready = false;
    return XIAOTAI_OK;
}

static xiaotai_err_t start(void *self, void **native)
{
    touch_t *t = self;
    if (native) *native = NULL;
    if (t->ready) return XIAOTAI_ERR_INVALID_STATE;
    const xiaotai_touch_i2c_config_t *c = &t->config;
    xiaotai_err_t err = xiaotai_i2c_probe(c->bus, c->address);
    if (err != XIAOTAI_OK) return err;
    static const uint8_t awake = 1;
    err = xiaotai_i2c_write(c->bus, c->address, CST_AUTO_SLEEP_REGISTER, &awake, 1);
    if (err != XIAOTAI_OK) return err;
    t->ready = true;
    return XIAOTAI_OK;
}

static xiaotai_err_t read(void *self, xiaotai_touch_point_t *points, size_t cap, size_t *count)
{
    touch_t *t = self;
    if (!count) return XIAOTAI_ERR_INVALID_ARG;
    *count = 0;
    if (cap && !points) return XIAOTAI_ERR_INVALID_ARG;
    if (!t->ready) return XIAOTAI_ERR_INVALID_STATE;
    if (!cap) return XIAOTAI_OK;
    uint8_t raw[CST_POINT_BYTES];
    const xiaotai_err_t err = xiaotai_i2c_read(t->config.bus, t->config.address, CST_POINT_REGISTER, raw, sizeof(raw));
    if (err != XIAOTAI_OK) return err;
    if (!(raw[0] & 0x0fU)) return XIAOTAI_OK;
    uint16_t x = (uint16_t)((raw[1] & 0xfU) << 8) | raw[2];
    uint16_t y = (uint16_t)((raw[3] & 0xfU) << 8) | raw[4];
    /* Same mirror-before-swap order as the other touch parts; the display
     * owns final clamping and optional jitter filtering. */
    if (t->config.mirror_x) x = (uint16_t)(t->config.width - x);
    if (t->config.mirror_y) y = (uint16_t)(t->config.height - y);
    points[0] = t->config.swap_xy ? (xiaotai_touch_point_t){.x = y, .y = x}
                                  : (xiaotai_touch_point_t){.x = x, .y = y};
    *count = 1;
    return XIAOTAI_OK;
}

xiaotai_err_t xiaotai_touch_cst816_create(const xiaotai_touch_i2c_config_t *c, xiaotai_touch_t *out)
{
    if (!out) return XIAOTAI_ERR_INVALID_ARG;
    *out = (xiaotai_touch_t){0};
    if (!c || !c->bus || c->address > 0x7f || !c->width || !c->height || c->interrupt_pin < -1)
        return XIAOTAI_ERR_INVALID_ARG;
    if (c->reset_pin != -1) return XIAOTAI_ERR_NOT_SUPPORTED;
    touch_t *t = xiaotai_mem_calloc(XIAOTAI_MEM_INTERNAL, 1, sizeof(*t));
    if (!t) return XIAOTAI_ERR_NO_MEM;
    t->config = *c;
    if (!t->config.address) t->config.address = CST_ADDRESS;
    *out = (xiaotai_touch_t){.self = t, .start = start, .stop = stop, .read = read};
    return XIAOTAI_OK;
}
