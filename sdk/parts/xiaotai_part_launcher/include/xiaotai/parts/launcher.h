// SPDX-License-Identifier: MIT
#pragma once
/* Parts library: the launcher, system firmware a device boots into before
 * this application. It installs applications into an application slot of
 * its own and keeps settings for the ones it starts (the Wi-Fi network).
 *
 * Probation. The bootloader such a system brings keeps a newly installed
 * application on probation: until the application confirms that it runs, a
 * restart goes back to the launcher instead. start() confirms once the
 * application has run for confirm_after_ms, so an image that crashes during
 * its first seconds returns the device to the launcher by itself. It also
 * records the running image as the last good one where the launcher looks
 * (record_space), only when that changed.
 *
 * Network. network() reads the Wi-Fi network the launcher keeps, without
 * changing it; a board hands it to the network engine as
 * xiaotai_network_t.launcher_network (xiaotai/hal.h).
 *
 * Clocks. The launcher's bootloader may come from a newer ESP-IDF than this
 * application and leave a clock off that this one expects on. Where the port
 * knows such a clock, the part turns it on while the application starts,
 * before app_main (esp-idf/launcher.c says which).
 *
 * The settings live in a key-value store of the launcher's (store), opened
 * for each access and closed again; this part never erases or repairs it.
 *
 * Calling tasks: start is [board], in the board's Init(); network is [engine]
 * (the network engine's worker). Both read flash: internal stacks only.
 * Memory: the confirmation runs once on a short-lived task with
 * XIAOTAI_LAUNCHER_CONFIRM_STACK_BYTES of internal stack, which exits. */
#include <stddef.h>
#include <stdint.h>
#include "xiaotai/port/err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define XIAOTAI_LAUNCHER_CONFIRM_STACK_BYTES 4096U

typedef struct {
    /* Static storage, all of them. */
    const char *store;          /* the launcher's settings store (a partition label) */
    const char *network_space;  /* namespace of the network it keeps; NULL: none */
    const char *ssid_key;
    const char *password_key;
    const char *record_space;   /* namespace for the last good image; NULL: nothing recorded */
    uint32_t confirm_after_ms;
} xiaotai_launcher_config_t;

/* [board] Keeps config (static storage) and, when this application runs from
 * an application slot the launcher installed, schedules the confirmation.
 * Idempotent. XIAOTAI_ERR_INVALID_ARG without a store. */
xiaotai_err_t xiaotai_launcher_start(const xiaotai_launcher_config_t *config);

/* [engine] The network the launcher keeps, for xiaotai_network_t's
 * launcher_network hook (self is unused). XIAOTAI_ERR_NOT_FOUND when it keeps
 * none, when it has no store or before start(); XIAOTAI_ERR_INVALID_SIZE when
 * a value does not fit; XIAOTAI_ERR_INVALID_STATE on a stack outside internal
 * RAM. ssid and password are wiped on any error. */
xiaotai_err_t xiaotai_launcher_network(void *self, char *ssid, size_t ssid_capacity, char *password,
                                       size_t password_capacity);

/* Host build only: the network the launcher keeps from now on (NULL ssid:
 * none; result other than XIAOTAI_OK: network() fails with it). */
void xiaotai_launcher_host_set_network(const char *ssid, const char *password, xiaotai_err_t result);

#ifdef __cplusplus
}
#endif
