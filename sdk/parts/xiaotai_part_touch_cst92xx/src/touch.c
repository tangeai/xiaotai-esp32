// SPDX-License-Identifier: MIT
#include "touch_io.h"
#include "xiaotai/port/mem.h"

enum {
    CST_ADDRESS = 0x5A,
    CST_REPORT = 0xD000,
    /* Point 0 (5 bytes), the point count, the 0xAB marker, then point 1. */
    CST_HEADER_BYTES = 7,
    CST_POINT_BYTES = 5,
    CST_POINTS = 2,
    CST_MARKER = 0xAB,
    CST_PRESSED = 0x06,     /* low nibble of a point's first byte, bit 0 ignored */
};

typedef struct {
    xiaotai_touch_i2c_config_t config;
    void *io;
} touch_t;

static xiaotai_err_t stop(void *self)
{
    touch_t *t = self;
    if (!t->io) return XIAOTAI_OK;
    const xiaotai_err_t err = xiaotai_cst92xx_io.close(t->io);
    if (err == XIAOTAI_OK) t->io = NULL;
    return err;
}

static xiaotai_err_t start(void *self, void **native)
{
    touch_t *t = self;
    if (native) *native = NULL;
    if (t->io) return XIAOTAI_ERR_INVALID_STATE;
    xiaotai_err_t err = xiaotai_i2c_probe(t->config.bus, t->config.address);
    if (err != XIAOTAI_OK) return err;
    return xiaotai_cst92xx_io.open(&t->config, &t->io);
}

static xiaotai_touch_point_t place(const touch_t *t, uint16_t x, uint16_t y)
{
    if (t->config.mirror_x) x = (uint16_t)(t->config.width - 1U - x);
    if (t->config.mirror_y) y = (uint16_t)(t->config.height - 1U - y);
    return t->config.swap_xy ? (xiaotai_touch_point_t){.x = y, .y = x} : (xiaotai_touch_point_t){.x = x, .y = y};
}

static xiaotai_err_t read(void *self, xiaotai_touch_point_t *points, size_t cap, size_t *count)
{
    touch_t *t = self;
    if (!count) return XIAOTAI_ERR_INVALID_ARG;
    *count = 0;
    if (cap && !points) return XIAOTAI_ERR_INVALID_ARG;
    if (!t->io) return XIAOTAI_ERR_INVALID_STATE;
    if (!cap) return XIAOTAI_OK;
    uint8_t raw[CST_HEADER_BYTES + CST_POINT_BYTES * (CST_POINTS - 1)];
    const size_t want = cap > 1 ? sizeof(raw) : CST_HEADER_BYTES;
    xiaotai_err_t err = xiaotai_cst92xx_io.read(t->io, CST_REPORT, raw, want);
    if (err != XIAOTAI_OK) return err;
    /* The controller holds the report until the host acknowledges it. */
    static const uint8_t ack[] = {CST_REPORT >> 8, CST_REPORT & 0xff, CST_MARKER};
    err = xiaotai_cst92xx_io.write(t->io, ack, sizeof(ack));
    if (err != XIAOTAI_OK) return err;
    if (raw[6] != CST_MARKER) return XIAOTAI_OK;
    size_t reported = raw[5] & 0x7fU;
    if (reported > CST_POINTS) reported = CST_POINTS;
    for (size_t i = 0; i < reported && *count < cap; ++i) {
        const size_t offset = i ? i * CST_POINT_BYTES + 2U : 0U;
        if (offset + CST_POINT_BYTES > want) break;
        const uint8_t *p = raw + offset;
        if ((p[0] & 0x0eU) != CST_PRESSED) continue;
        const uint16_t x = (uint16_t)((p[1] << 4) | (p[3] >> 4));
        const uint16_t y = (uint16_t)((p[2] << 4) | (p[3] & 0x0fU));
        if (x >= t->config.width || y >= t->config.height) continue;
        points[(*count)++] = place(t, x, y);
    }
    return XIAOTAI_OK;
}

xiaotai_err_t xiaotai_touch_cst92xx_create(const xiaotai_touch_i2c_config_t *c, xiaotai_touch_t *out)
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
