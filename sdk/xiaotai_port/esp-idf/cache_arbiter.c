// SPDX-License-Identifier: MIT
/* ESP32-P4 and ESP32-S31: keep the L1 data cache arbiter in round-robin mode.
 *
 * ESP-IDF 6.1's cache_hal_init() sets the arbitration of every cache to
 * "arbitrary" (undef_op = 2); 5.5 and 6.0 leave the reset value 0. On every
 * ESP32-P4 revision the L1 data cache, which both cores share, can livelock
 * in that mode: while one core spins on one cached address (a c.lw + branch
 * loop), a cache miss on the other core may never be served. The waiting
 * access ends in the HP core's DBUS timeout, raised as a load or store access
 * fault on a valid address. Espressif confirmed this in esp-idf issue 19369
 * (IDFGH-18624) and recommends l1_dcache_undef_op = 0; the instruction cache
 * and the L2 cache may stay at 2.
 *
 * At boot CPU1 spins exactly like that in esp_startup_start_app_other_cores()
 * while CPU0 fills the first task stacks; on the P4 those stacks sit in L2MEM,
 * which goes through the L1 cache, so some boots stop in ROM memset
 * (prvInitialiseNewTask) before app_main, depending on the code layout.
 *
 * The ESP32-S31 has the same shared L1 data cache and the same 6.1 default.
 * Its internal RAM does not go through the cache, so the boot wait is safe,
 * but PSRAM (heap, and code and rodata run from PSRAM) does: on the bench a
 * spin on a PSRAM word against misses on PSRAM or rodata on the other core
 * ends in the same DBUS timeout within seconds at 2, and never at 0.
 *
 * Constructors run on CPU0 after cache_hal_init() and before CPU1 leaves its
 * delayed wait, so this covers the boot and everything after it; ESP-IDF 6.1
 * writes the field only in cache_hal_init(). Remove this once the ESP-IDF in
 * use carries Espressif's fix. */
#include "esp_idf_version.h"
#include "sdkconfig.h"

#if (CONFIG_IDF_TARGET_ESP32P4 || CONFIG_IDF_TARGET_ESP32S31) && !CONFIG_ESP_SYSTEM_SINGLE_CORE_MODE && \
    ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6, 1, 0)
#include "hal/cache_ll.h"

__attribute__((constructor(101))) static void l1_dcache_round_robin(void)
{
    cache_ll_preload_set_strategy(1, CACHE_TYPE_DATA, CACHE_LL_ID_ALL, CACHE_LL_PRELOAD_UNTIL_FETCH_DONE);
}
#endif

/* Referenced with -u so that the linker keeps the constructor above. */
void xiaotai_port_cache_arbiter_link(void);
void xiaotai_port_cache_arbiter_link(void) {}
