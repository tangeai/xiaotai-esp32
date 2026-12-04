// SPDX-License-Identifier: MIT
/* bus_io pins on the ESP-IDF GPIO driver (driver/gpio.h), and the eFuse that
 * gives the flash supply pin to GPIO use. */
#include "bus_io.h"

#include "driver/gpio.h"
#include "esp_efuse.h"
#include "esp_efuse_table.h"
#include "sdkconfig.h"

/* The chips whose eFuse table has VDD_SPI_AS_GPIO; the same in ESP-IDF 5.5.4
 * to 6.1.0. No SOC capability names the field. */
#if CONFIG_IDF_TARGET_ESP32C3 || CONFIG_IDF_TARGET_ESP32C5 || CONFIG_IDF_TARGET_ESP32C6 || \
    CONFIG_IDF_TARGET_ESP32C61 || CONFIG_IDF_TARGET_ESP32H2 || CONFIG_IDF_TARGET_ESP32H21
#define BUS_IO_VDD_SPI_AS_GPIO 1
#else
#define BUS_IO_VDD_SPI_AS_GPIO 0
#endif

xiaotai_err_t xiaotai_bus_io_pin_setup(const xiaotai_gpio_config_t *config, bool output, bool level)
{
    /* Outputs keep their input buffer (INPUT_OUTPUT) so a line reads back the
     * level the pin is at; enabling the buffer does not change what the pin
     * drives. */
    gpio_mode_t mode = GPIO_MODE_INPUT;
    if (output) mode = config->open_drain ? GPIO_MODE_INPUT_OUTPUT_OD : GPIO_MODE_INPUT_OUTPUT;
    const gpio_config_t pin = {
        .pin_bit_mask = 1ULL << config->pin,
        .mode = mode,
        .pull_up_en = config->pull_up ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
        .pull_down_en = config->pull_down ? GPIO_PULLDOWN_ENABLE : GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    if (output) {
        /* Latch the level before the pin starts driving (an amplifier enable
         * must not pulse on at boot), and again after: configuring an output
         * leaves the output register as it was, the second write makes that
         * independent of the driver version. */
        esp_err_t err = gpio_set_level(config->pin, level);
        if (err != ESP_OK) return err;
        err = gpio_config(&pin);
        if (err != ESP_OK) return err;
        return gpio_set_level(config->pin, level);
    }
    return gpio_config(&pin);
}

xiaotai_err_t xiaotai_bus_io_pin_set(int pin, bool level)
{
    return gpio_set_level(pin, level ? 1U : 0U);
}

xiaotai_err_t xiaotai_bus_io_pin_get(int pin, bool *level)
{
    if (!GPIO_IS_VALID_GPIO(pin)) return XIAOTAI_ERR_INVALID_ARG;
    *level = gpio_get_level(pin) != 0;
    return XIAOTAI_OK;
}

bool xiaotai_bus_io_vdd_spi_as_gpio(void)
{
#if BUS_IO_VDD_SPI_AS_GPIO
    return esp_efuse_read_field_bit(ESP_EFUSE_VDD_SPI_AS_GPIO);
#else
    return false;
#endif
}
