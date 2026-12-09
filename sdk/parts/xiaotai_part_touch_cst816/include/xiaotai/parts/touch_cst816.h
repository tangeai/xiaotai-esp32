// SPDX-License-Identifier: MIT
#pragma once
/* Parts library: CST816-family capacitive touch controllers (CST816S,
 * CST816T, CST820) on I2C, as a touch driver for the display part
 * (xiaotai/parts/display.h). They report one touch point. */
#include "xiaotai/parts/display.h"

#ifdef __cplusplus
extern "C" {
#endif

/* [board] Touches no hardware; the configuration is copied. The part drives
 * no pins: reset_pin must be -1 (a board resets the controller through a
 * display power step) and the interrupt is not used. start() turns the
 * controller's automatic standby off, because a sleeping controller does not
 * answer on the bus until it is touched. */
xiaotai_err_t xiaotai_touch_cst816_create(const xiaotai_touch_i2c_config_t *config, xiaotai_touch_t *touch);

#ifdef __cplusplus
}
#endif
