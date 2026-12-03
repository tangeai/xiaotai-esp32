// SPDX-License-Identifier: MIT
#ifdef ESP_PLATFORM
#include "esp_efuse.h"
#include "esp_efuse_table.h"
#endif

extern "C" bool xiaotai_xmini_vdd_spi_as_gpio()
{
#ifdef ESP_PLATFORM
    return esp_efuse_read_field_bit(ESP_EFUSE_VDD_SPI_AS_GPIO);
#else
    return false;
#endif
}
