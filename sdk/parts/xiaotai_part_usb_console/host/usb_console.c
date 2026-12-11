// SPDX-License-Identifier: MIT
/* Host build: there is no USB device; the console stays the host's standard
 * streams. start only checks its arguments, so board tests can run. */
#include "xiaotai/parts/usb_console.h"

xiaotai_err_t xiaotai_usb_console_start(const xiaotai_usb_console_config_t *config)
{
    return config && config->product ? XIAOTAI_OK : XIAOTAI_ERR_INVALID_ARG;
}
