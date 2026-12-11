// SPDX-License-Identifier: MIT
#pragma once
/* Parts library: CST92xx-family capacitive touch controllers (CST9217,
 * CST9220) on I2C, as a touch driver for the display part
 * (xiaotai/parts/display.h). Their registers have 16-bit addresses: the
 * report starts at 0xD000 and the host acknowledges each report. Up to two
 * points are read. */
#include "xiaotai/parts/display.h"

#ifdef __cplusplus
extern "C" {
#endif

/* [board] Touches no hardware; the configuration is copied. The part drives
 * no pins: reset_pin must be -1 (a board resets the controller through a
 * display power step) and the interrupt is not used. */
xiaotai_err_t xiaotai_touch_cst92xx_create(const xiaotai_touch_i2c_config_t *config, xiaotai_touch_t *touch);

#ifdef __cplusplus
}
#endif
