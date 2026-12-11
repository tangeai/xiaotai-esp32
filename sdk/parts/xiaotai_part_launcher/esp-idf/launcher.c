// SPDX-License-Identifier: MIT
/* ESP-IDF: the launcher's settings are an NVS partition of its own; the
 * probation is the OTA image state of the slot it installed us into. */
#include "xiaotai/parts/launcher.h"

#include <stdbool.h>
#include <string.h>
#include "esp_err.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "esp_idf_version.h"
#include "sdkconfig.h"
#include "xiaotai/port/log.h"
#include "xiaotai/port/os.h"

static const xiaotai_launcher_config_t *s_config;
static xiaotai_mutex_t s_lock;
static xiaotai_task_t s_task;

#if CONFIG_IDF_TARGET_ESP32S31 && ESP_IDF_VERSION < ESP_IDF_VERSION_VAL(6, 2, 0)
#include "soc/hp_alive_sys_reg.h"
#include "soc/pmu_reg.h"
#include "soc/soc.h"
/* A launcher's bootloader built with ESP-IDF 6.2 powers the BBPLL down and
 * leaves it to the application to power up what it uses. ESP-IDF before 6.2
 * never powers it up on ESP32-S31 (it is on after a chip reset), so its
 * 80/160/240 MHz clocks stay dead and the first peripheral clocked from them
 * waits forever (UART0's register update, with interrupts masked). Power it
 * up before any of that runs, as ESP-IDF 6.2's clk_ll_bbpll_enable() does;
 * on a BBPLL already running this changes nothing. */
static bool s_bbpll_restored;

__attribute__((constructor)) static void launcher_power_bbpll(void)
{
    s_bbpll_restored = !(REG_READ(HP_ALIVE_SYS_HP_CLK_CTRL_REG) & HP_ALIVE_SYS_HP_SPLL_480M_CLK_EN) ||
                       !(REG_READ(PMU_HP_ACTIVE_HP_CK_POWER_REG) & PMU_HP_ACTIVE_XPD_BBPLL);
    SET_PERI_REG_MASK(PMU_IMM_HP_CK_POWER_1_REG, PMU_TIE_HIGH_XPD_BBPLL | PMU_TIE_HIGH_XPD_BBPLL_I2C);
    SET_PERI_REG_MASK(PMU_IMM_HP_CK_POWER_1_REG, PMU_TIE_HIGH_GLOBAL_BBPLL_ICG);
    SET_PERI_REG_MASK(HP_ALIVE_SYS_HP_CLK_CTRL_REG, HP_ALIVE_SYS_HP_SPLL_480M_CLK_EN);
    SET_PERI_REG_MASK(PMU_HP_ACTIVE_HP_CK_POWER_REG, PMU_HP_ACTIVE_XPD_BBPLL_I2C | PMU_HP_ACTIVE_XPD_BBPLL);
}
#else
static const bool s_bbpll_restored = false;
#endif

static xiaotai_err_t from_esp(esp_err_t err)
{
    switch (err) {
    case ESP_OK: return XIAOTAI_OK;
    case ESP_ERR_NOT_FOUND:
    case ESP_ERR_NVS_NOT_FOUND:
    case ESP_ERR_NVS_PART_NOT_FOUND: return XIAOTAI_ERR_NOT_FOUND;
    case ESP_ERR_NVS_INVALID_LENGTH: return XIAOTAI_ERR_INVALID_SIZE;
    case ESP_ERR_NO_MEM: return XIAOTAI_ERR_NO_MEM;
    default: return XIAOTAI_FAIL;
    }
}

/* The store is opened for each access and closed again: it costs no memory
 * while unused, and nothing here can leave it in another state. */
static esp_err_t store_open(const char *space, nvs_open_mode_t mode, nvs_handle_t *handle)
{
    esp_err_t err = nvs_flash_init_partition(s_config->store);
    if (err == ESP_OK) {
        err = nvs_open_from_partition(s_config->store, space, mode, handle);
        if (err != ESP_OK) (void)nvs_flash_deinit_partition(s_config->store);
    }
    return err;
}

static void store_close(nvs_handle_t handle)
{
    nvs_close(handle);
    (void)nvs_flash_deinit_partition(s_config->store);
}

xiaotai_err_t xiaotai_launcher_network(void *self, char *ssid, size_t ssid_capacity, char *password,
                                       size_t password_capacity)
{
    (void)self;
    if (!ssid || !password || !ssid_capacity || !password_capacity) return XIAOTAI_ERR_INVALID_ARG;
    memset(ssid, 0, ssid_capacity);
    memset(password, 0, password_capacity);
    const xiaotai_launcher_config_t *config = s_config;
    if (!config || !config->network_space) return XIAOTAI_ERR_NOT_FOUND;
    const xiaotai_err_t stack = xiaotai_require_internal_stack("launcher network");
    if (stack != XIAOTAI_OK) return stack;
    if (!xiaotai_mutex_lock(&s_lock, XIAOTAI_WAIT_FOREVER)) return XIAOTAI_ERR_TIMEOUT;
    nvs_handle_t handle;
    esp_err_t err = store_open(config->network_space, NVS_READONLY, &handle);
    if (err == ESP_OK) {
        size_t size = ssid_capacity;
        err = nvs_get_str(handle, config->ssid_key, ssid, &size);
        size = password_capacity;
        if (err == ESP_OK) err = nvs_get_str(handle, config->password_key, password, &size);
        store_close(handle);
    }
    xiaotai_mutex_unlock(&s_lock);
    if (err != ESP_OK) {
        memset(ssid, 0, ssid_capacity);
        memset(password, 0, password_capacity);
    }
    return from_esp(err);
}

/* Where the launcher looks for the image that last ran well; written only when
 * it changed, so a normal boot writes nothing. */
static esp_err_t record(const esp_partition_t *running, bool *written)
{
    nvs_handle_t handle;
    esp_err_t err = store_open(s_config->record_space, NVS_READWRITE, &handle);
    if (err != ESP_OK) return err;
    uint32_t last_good = 0, target = 0;
    const bool same = nvs_get_u32(handle, "last_good", &last_good) == ESP_OK && last_good == running->address &&
                      nvs_get_u32(handle, "target", &target) == ESP_OK && target == 0;
    if (!same) {
        err = nvs_set_u32(handle, "last_good", running->address);
        if (err == ESP_OK) err = nvs_set_u32(handle, "target", 0);
        if (err == ESP_OK) err = nvs_commit(handle);
        *written = err == ESP_OK;
    }
    store_close(handle);
    return err;
}

static void confirm_main(void *arg)
{
    (void)arg;
    xiaotai_delay_ms(s_config->confirm_after_ms);
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state = ESP_OTA_IMG_UNDEFINED;
    const bool pending = esp_ota_get_state_partition(running, &state) == ESP_OK &&
                         state == ESP_OTA_IMG_PENDING_VERIFY;
    esp_err_t err = pending ? esp_ota_mark_app_valid_cancel_rollback() : ESP_OK;
    bool written = false;
    if (err == ESP_OK && s_config->record_space && xiaotai_mutex_lock(&s_lock, XIAOTAI_WAIT_FOREVER)) {
        err = record(running, &written);
        xiaotai_mutex_unlock(&s_lock);
    }
    const unsigned free_stack = (unsigned)xiaotai_task_current_stack_free();
    if (err != ESP_OK)
        XIAOTAI_LOGW("launcher", "confirm failed: pending=%d error=0x%x stack_free=%u", pending, (unsigned)err,
                     free_stack);
    else if (pending || written)
        XIAOTAI_LOGI("launcher", "confirmed: pending=%d recorded=%d stack_free=%u", pending, written, free_stack);
    xiaotai_task_exit();
}

xiaotai_err_t xiaotai_launcher_start(const xiaotai_launcher_config_t *config)
{
    if (!config || !config->store || (config->network_space && (!config->ssid_key || !config->password_key)))
        return XIAOTAI_ERR_INVALID_ARG;
    if (s_config) return XIAOTAI_OK;
    xiaotai_err_t err = xiaotai_mutex_init(&s_lock);
    if (err != XIAOTAI_OK) return err;
    s_config = config;
    if (s_bbpll_restored) XIAOTAI_LOGI("launcher", "bbpll powered up at start");
    const esp_partition_t *running = esp_ota_get_running_partition();
    if (!running || running->subtype < ESP_PARTITION_SUBTYPE_APP_OTA_MIN ||
        running->subtype >= ESP_PARTITION_SUBTYPE_APP_OTA_MAX)
        return XIAOTAI_OK;  /* not in a slot the launcher installs into: nothing to confirm */
    const xiaotai_task_config_t task = {
        .name = "launcher",
        .entry = confirm_main,
        .stack_bytes = XIAOTAI_LAUNCHER_CONFIRM_STACK_BYTES,
        .stack = XIAOTAI_MEM_INTERNAL,  /* writes flash */
        .priority = 1,
        .core = XIAOTAI_CORE_ANY,
    };
    return xiaotai_task_create(&task, &s_task);
}
