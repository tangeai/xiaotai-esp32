# SPDX-License-Identifier: MIT
# XiaoTai parts library: the launcher a device boots into before this
# application (xiaotai/parts/launcher.h).
if(ESP_PLATFORM)
    idf_component_register(SRCS esp-idf/launcher.c INCLUDE_DIRS "include"
                           REQUIRES xiaotai_port
                           PRIV_REQUIRES app_update esp_partition nvs_flash)
    return()
endif()

# Host build (tests/sdk; helpers in sdk/cmake/xiaotai_host.cmake).
xiaotai_host_require(xiaotai_port)
add_library(xiaotai_part_launcher STATIC host/launcher.c)
target_include_directories(xiaotai_part_launcher PUBLIC include)
target_link_libraries(xiaotai_part_launcher PUBLIC xiaotai_port)
