# SPDX-License-Identifier: MIT
# XiaoTai parts library: the console on the chip's USB OTG port
# (xiaotai/parts/usb_console.h), on TinyUSB.
if(ESP_PLATFORM)
    idf_component_register(SRCS esp-idf/usb_console.c INCLUDE_DIRS "include"
                           REQUIRES xiaotai_port
                           PRIV_REQUIRES esp_system esp_hw_support esp_hal_wdt freertos
                                         espressif__esp_tinyusb)
    return()
endif()

# Host build (tests/sdk; helpers in sdk/cmake/xiaotai_host.cmake).
xiaotai_host_require(xiaotai_port)
add_library(xiaotai_part_usb_console STATIC host/usb_console.c)
target_include_directories(xiaotai_part_usb_console PUBLIC include)
target_link_libraries(xiaotai_part_usb_console PUBLIC xiaotai_port)
