// SPDX-License-Identifier: MIT
#pragma once
/* Parts library: the console on the chip's USB OTG port, for boards whose
 * only USB port goes to the OTG controller rather than to a USB Serial/JTAG
 * unit or a USB-to-UART bridge.
 *
 * The part runs a USB device with one CDC-ACM serial port (TinyUSB on
 * ESP-IDF), registers it as the console (xiaotai/port/console.h) and sends
 * the standard output and error streams, so the log, to it. With
 * auto_download it follows the flashing tool's reset sequence on the serial
 * port's DTR and RTS lines: a reset with DTR set restarts the chip in its
 * download mode, any other one restarts it normally, as a USB-to-UART bridge
 * wired to EN and the boot pin would. The download restart is there only
 * where the platform implementation has one; elsewhere every reset restarts
 * normally. The ROM's download port comes back as another USB device:
 * tools/usb_download.py finds it.
 *
 * Calling tasks: start is [board], first in the board's Init() so that the
 * console is up even when a later part fails. */
#include <stdbool.h>
#include "xiaotai/port/err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *product;    /* USB product string; static storage */
    bool auto_download;
} xiaotai_usb_console_config_t;

/* [board] Starts the USB device and registers the console. Idempotent.
 * XIAOTAI_ERR_NOT_SUPPORTED where the platform has no USB OTG device. */
xiaotai_err_t xiaotai_usb_console_start(const xiaotai_usb_console_config_t *config);

#ifdef __cplusplus
}
#endif
