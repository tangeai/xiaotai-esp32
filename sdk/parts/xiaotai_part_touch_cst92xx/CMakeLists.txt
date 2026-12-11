# SPDX-License-Identifier: MIT
# XiaoTai parts library: CST92xx-family touch controllers
# (xiaotai/parts/touch_cst92xx.h), as a touch driver. The report decoding is
# portable; the 16-bit register transfers are platform code.
set(sources src/touch.c)
if(ESP_PLATFORM)
    idf_component_register(SRCS ${sources} esp-idf/touch_io.c
                           INCLUDE_DIRS "include" PRIV_INCLUDE_DIRS "src"
                           REQUIRES xiaotai_port xiaotai_hal xiaotai_part_bus xiaotai_part_display
                           PRIV_REQUIRES esp_driver_i2c)
    return()
endif()

# Host build (tests/sdk; helpers in sdk/cmake/xiaotai_host.cmake).
xiaotai_host_require(xiaotai_port xiaotai_hal xiaotai_part_bus xiaotai_part_display)
add_library(xiaotai_part_touch_cst92xx STATIC ${sources} host/touch_io.c)
target_include_directories(xiaotai_part_touch_cst92xx PUBLIC include host/include PRIVATE src)
target_link_libraries(xiaotai_part_touch_cst92xx PUBLIC xiaotai_port xiaotai_hal xiaotai_part_bus xiaotai_part_display)
if(XIAOTAI_HOST_TESTS)
    add_subdirectory(test)
endif()
