// SPDX-License-Identifier: MIT
/* ESP-IDF: the console on the USB OTG port, one CDC-ACM serial port of a
 * TinyUSB device (esp_tinyusb).
 *
 * Input stays in TinyUSB's receive FIFO, which refuses the host's next packet
 * while it is full, so nothing is lost and the console's own receive buffer is
 * not needed. Output goes through the same transmit FIFO as the standard
 * streams, which esp_tinyusb's VFS driver sends there; the console's output
 * lock is the stdout lock, so the two never interleave.
 *
 * A port nobody has opened takes no bytes. A write that waited
 * XIAOTAI_CONSOLE_WRITE_TIMEOUT_MS for room marks the port stalled; until the
 * host takes bytes again, writes that find the FIFO full give up at once
 * instead of waiting each time. The VFS driver never waits: while DTR is off
 * TinyUSB lets it overwrite the oldest bytes. */
#include "xiaotai/parts/usb_console.h"

#include <stdatomic.h>
#include <stdio.h>
#include "sdkconfig.h"
#include "soc/soc_caps.h"
#include "xiaotai/port/console.h"

#if SOC_USB_OTG_SUPPORTED
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "tinyusb.h"
#include "tinyusb_cdc_acm.h"
#include "tinyusb_console.h"
#include "tinyusb_default_config.h"

#if CONFIG_IDF_TARGET_ESP32S31
#include "esp_rom_sys.h"
#include "hal/wdt_hal.h"
#include "soc/cnnt_sys_reg.h"
#include "soc/hp_alive_sys_reg.h"
#include "soc/hp_sys_clkrst_reg.h"
#include "soc/lp_system_reg.h"
#include "soc/reg_base.h"
#include "soc/soc.h"
#define HAS_DOWNLOAD_RESET 1
/* cnnt_sys_reg.h names its base DR_REG_CNNT_BASE, which IDF 6.1 does not define. */
#define USB_OTG20_CTRL_REG (DR_REG_CNNT_SYS_REG_BASE + 0x30)
#endif

#define ITF TINYUSB_CDC_ACM_0
static const char *TAG = "usb_console";

static SemaphoreHandle_t s_rx_ready;
static atomic_bool s_stalled;
static bool s_started, s_auto_download;
/* Line state, seen only by the TinyUSB task. */
static bool s_armed, s_prev_rts;

static char s_serial[18];
static const char *s_strings[] = {
    (const char[]){0x09, 0x04},             /* 0: English (0x0409) */
    CONFIG_TINYUSB_DESC_MANUFACTURER_STRING, /* 1 */
    NULL,                                   /* 2: product, from the config */
    s_serial,                               /* 3: the chip's MAC */
    CONFIG_TINYUSB_DESC_CDC_STRING,          /* 4: the CDC interface */
};

static TickType_t ticks(uint32_t ms)
{
    const uint64_t rounded = ((uint64_t)ms * configTICK_RATE_HZ + 999U) / 1000U;
    return rounded >= portMAX_DELAY ? portMAX_DELAY - 1 : (TickType_t)rounded;
}

/* ---- console backend ---- */

static xiaotai_err_t backend_open(size_t rx)
{
    (void)rx; /* TinyUSB's FIFO (CONFIG_TINYUSB_CDC_RX_BUFSIZE) holds input */
    return XIAOTAI_OK;
}

static size_t backend_read(char *data, size_t size, uint32_t timeout_ms)
{
    const TickType_t began = xTaskGetTickCount(), wait = ticks(timeout_ms);
    for (;;) {
        size_t n = 0;
        if (tinyusb_cdcacm_read(ITF, (uint8_t *)data, size, &n) == ESP_OK && n) return n;
        const TickType_t spent = xTaskGetTickCount() - began;
        if (spent >= wait || xSemaphoreTake(s_rx_ready, wait - spent) != pdTRUE) return 0;
    }
}

static xiaotai_err_t backend_write(const char *data, size_t size, size_t *accepted)
{
    *accepted = 0;
    if (!tud_ready()) return XIAOTAI_FAIL;
    const TickType_t wait = ticks(XIAOTAI_CONSOLE_WRITE_TIMEOUT_MS);
    TickType_t progress = xTaskGetTickCount();
    for (;;) {
        const size_t n = tinyusb_cdcacm_write_queue(ITF, (const uint8_t *)data + *accepted, size - *accepted);
        (void)tinyusb_cdcacm_write_flush(ITF, 0);
        *accepted += n;
        if (*accepted == size) {
            atomic_store(&s_stalled, false);
            return XIAOTAI_OK;
        }
        if (n) {
            atomic_store(&s_stalled, false);
            progress = xTaskGetTickCount();
        } else if (atomic_load(&s_stalled) || xTaskGetTickCount() - progress >= wait) {
            atomic_store(&s_stalled, true);
            return XIAOTAI_ERR_TIMEOUT;
        }
        vTaskDelay(1);
    }
}

static xiaotai_err_t backend_flush(void)
{
    /* Log text still in stdio's buffer goes into the FIFO ahead of the
     * caller's bytes; the FIFO keeps the order, so nothing has to wait. */
    if (fflush(stdout) != 0) return XIAOTAI_FAIL;
    (void)tinyusb_cdcacm_write_flush(ITF, 0);
    return XIAOTAI_OK;
}

static bool backend_connected(void)
{
    return tud_ready();
}

static const xiaotai_console_backend_t s_backend = {
    .device = "usb-cdc", .open = backend_open, .read = backend_read, .write = backend_write,
    .flush = backend_flush, .connected = backend_connected,
};

/* ---- TinyUSB callbacks (TinyUSB task) ---- */

#ifdef HAS_DOWNLOAD_RESET
/* Restarts in the ROM's download mode, which then serves the same USB port.
 * The device detaches; the controller and PHY go back into reset with their
 * power-on settings (the PHY controls are in the always-on domain, which a
 * system reset may leave as the app set them); the download flag is set (an
 * LP bit, kept across a system reset); the system resets by software. No
 * watchdog may be left running: one armed for the reset keeps resetting the
 * ROM, which then never shows up on the bus (seen on ESP-Mosaico). */
static void reboot_to_download(void)
{
    tud_disconnect();
    esp_rom_delay_us(20000);
    wdt_hal_context_t rwdt = RWDT_HAL_CONTEXT_DEFAULT();
    wdt_hal_write_protect_disable(&rwdt);
    wdt_hal_disable(&rwdt);
    wdt_hal_write_protect_enable(&rwdt);
    REG_SET_BIT(USB_OTG20_CTRL_REG,
                CNNT_SYS_USB_OTG20_PHY_RST_EN | CNNT_SYS_USB_OTG20_AHB_RST_EN | CNNT_SYS_USB_OTG20_APB_RST_EN);
    REG_CLR_BIT(USB_OTG20_CTRL_REG, CNNT_SYS_USB_OTG20_ULPI_CLK_EN |
                CNNT_SYS_USB_OTG20_PHYREF_CLK_SRC_SEL_M | CNNT_SYS_USB_OTG20_PHYREF_CLK_EN);
    REG_SET_BIT(USB_OTG20_CTRL_REG, CNNT_SYS_USB_OTG20_UTMIFS_CLK_EN);
    REG_CLR_BIT(HP_SYS_CLKRST_USB_OTGHS_CTRL0_REG,
                HP_SYS_CLKRST_REG_USB_OTGHS_APB_CLK_EN | HP_SYS_CLKRST_REG_USB_OTGHS_SYS_CLK_EN);
    REG_WRITE(HP_ALIVE_SYS_USB_CTRL_REG, REG_READ(HP_ALIVE_SYS_USB_CTRL_REG) & ~0x1FU);     /* pulls, VBUS */
    REG_WRITE(HP_ALIVE_SYS_USB_OTGHS_CTRL_REG, (REG_READ(HP_ALIVE_SYS_USB_OTGHS_CTRL_REG) & ~0xFFFU) |
              HP_ALIVE_SYS_REG_USB_OTGHS_PHY_SUSPENDM_FORCE_EN | HP_ALIVE_SYS_REG_USB_OTGHS_PHY_REFCLK_MODE);
    REG_SET_BIT(LP_SYSTEM_REG_SYS_CTRL_REG, LP_SYSTEM_REG_FORCE_DOWNLOAD_BOOT);
    esp_rom_software_reset_system();
    for (;;) {}
}
#endif

static void reboot(bool download)
{
#ifdef HAS_DOWNLOAD_RESET
    if (download) reboot_to_download();
#else
    (void)download;
#endif
    esp_restart();
}

/* The flashing tool's reset as a USB-to-UART bridge wired to EN (RTS) and the
 * boot pin (DTR) would see it: RTS raised with DTR low arms; RTS falling then
 * restarts, into the download mode when DTR is high at that moment. A
 * terminal that opens with both lines high and closes with both low never
 * arms, so closing it does not restart the chip. */
static void on_line_state(int itf, cdcacm_event_t *event)
{
    (void)itf;
    const bool dtr = event->line_state_changed_data.dtr, rts = event->line_state_changed_data.rts;
    if (s_auto_download) {
        if (!dtr && rts) s_armed = true;
        else if (s_armed && s_prev_rts && !rts) reboot(dtr);
        else if (!rts) s_armed = false;
    }
    s_prev_rts = rts;
}

static void on_rx(int itf, cdcacm_event_t *event)
{
    (void)itf; (void)event;
    xSemaphoreGive(s_rx_ready);
}

static void on_event(tinyusb_event_t *event, void *arg)
{
    (void)arg;
    if (event->id == TINYUSB_EVENT_DETACHED) s_armed = s_prev_rts = false;
}

xiaotai_err_t xiaotai_usb_console_start(const xiaotai_usb_console_config_t *config)
{
    if (!config || !config->product) return XIAOTAI_ERR_INVALID_ARG;
    if (s_started) return XIAOTAI_OK;
    s_rx_ready = s_rx_ready ? s_rx_ready : xSemaphoreCreateBinary();
    if (!s_rx_ready) return XIAOTAI_ERR_NO_MEM;
    s_auto_download = config->auto_download;

    uint8_t mac[6] = {0};
    (void)esp_read_mac(mac, ESP_MAC_BASE);
    snprintf(s_serial, sizeof(s_serial), "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    s_strings[2] = config->product;

    tinyusb_config_t usb = TINYUSB_DEFAULT_CONFIG(on_event);
    usb.descriptor.string = s_strings;
    usb.descriptor.string_count = sizeof(s_strings) / sizeof(s_strings[0]);
    esp_err_t err = tinyusb_driver_install(&usb);
    if (err == ESP_OK) {
        const tinyusb_config_cdcacm_t acm = {
            .cdc_port = ITF, .callback_rx = on_rx, .callback_line_state_changed = on_line_state,
        };
        err = tinyusb_cdcacm_init(&acm);
    }
    if (err == ESP_OK) err = tinyusb_console_init(ITF);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "start failed: %s", esp_err_to_name(err));
        return err == ESP_ERR_NO_MEM ? XIAOTAI_ERR_NO_MEM : XIAOTAI_FAIL;
    }
    xiaotai_console_set_backend(&s_backend);
    s_started = true;
    return XIAOTAI_OK;
}

#else /* !SOC_USB_OTG_SUPPORTED */

xiaotai_err_t xiaotai_usb_console_start(const xiaotai_usb_console_config_t *config)
{
    return config && config->product ? XIAOTAI_ERR_NOT_SUPPORTED : XIAOTAI_ERR_INVALID_ARG;
}

#endif
