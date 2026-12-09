# SPDX-License-Identifier: MIT
# XiaoTai parts library: CST816-family touch controllers
# (xiaotai/parts/touch_cst816.h), as a touch driver. Portable: the registers
# are read through the bus part, so there is no platform code.
set(sources src/touch.c)
if(ESP_PLATFORM)
    idf_component_register(SRCS ${sources} INCLUDE_DIRS "include"
                           REQUIRES xiaotai_port xiaotai_hal xiaotai_part_bus xiaotai_part_display)
    return()
endif()

# Host build (tests/sdk; helpers in sdk/cmake/xiaotai_host.cmake).
xiaotai_host_require(xiaotai_port xiaotai_hal xiaotai_part_bus xiaotai_part_display)
add_library(xiaotai_part_touch_cst816 STATIC ${sources})
target_include_directories(xiaotai_part_touch_cst816 PUBLIC include)
target_link_libraries(xiaotai_part_touch_cst816 PUBLIC xiaotai_port xiaotai_hal xiaotai_part_bus xiaotai_part_display)
if(XIAOTAI_HOST_TESTS)
    add_subdirectory(test)
endif()
