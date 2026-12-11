// SPDX-License-Identifier: MIT
#pragma once
/* What the CST92xx part needs from the platform: one device on the board's
 * bus with 16-bit register reads and plain writes. esp-idf/ adds the device
 * to the bus part's native handle; host/ is a fake device for tests
 * (xiaotai_touch_cst92xx_host.h). */
#include "xiaotai/parts/touch_cst92xx.h"

typedef struct {
    xiaotai_err_t (*open)(const xiaotai_touch_i2c_config_t *config, void **io);
    xiaotai_err_t (*close)(void *io);
    /* Writes the big-endian register address, then reads size bytes. */
    xiaotai_err_t (*read)(void *io, uint16_t reg, uint8_t *data, size_t size);
    xiaotai_err_t (*write)(void *io, const uint8_t *data, size_t size);
} cst92xx_io_t;

extern const cst92xx_io_t xiaotai_cst92xx_io;
