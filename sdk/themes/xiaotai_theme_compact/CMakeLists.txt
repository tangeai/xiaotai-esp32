# SPDX-License-Identifier: MIT
# XiaoTai compact theme for small upright colour displays
# (xiaotai/theme_compact.h): its own LVGL drawing of every generic view kind,
# made for chips without external RAM. It draws with the colour theme kit's
# fonts and icons (the 26 px face included, so theme.json sets
# THEME_LCD_LARGE_TEXT) and its simple face (a few shapes, no tables), and
# nothing else of the kit: none of the kit's pages or its animated face are
# linked.
set(sources src/compact_theme.c src/compact_kit.c src/compact_pages.c src/compact_form.c)
set(requires xiaotai_port xiaotai_framework xiaotai_hal xiaotai_ui xiaotai_theme_lcd_kit)
if(ESP_PLATFORM)
    # The kit links the 26 px face only with THEME_LCD_LARGE_TEXT; the sdkconfig is not read yet in
    # the early expansion pass.
    if(NOT CMAKE_BUILD_EARLY_EXPANSION AND NOT CONFIG_XIAOTAI_THEME_LCD_LARGE_TEXT)
        message(FATAL_ERROR "theme_compact draws with the kit's 26 px face: its manifest sets THEME_LCD_LARGE_TEXT")
    endif()
    idf_component_register(SRCS ${sources} INCLUDE_DIRS "include" REQUIRES ${requires} PRIV_REQUIRES lvgl)
    return()
endif()
# Host build (tests/sdk; helpers in sdk/cmake/xiaotai_host.cmake).
xiaotai_host_require(${requires})
if(TARGET lvgl::lvgl)
    add_library(xiaotai_theme_compact STATIC ${sources})
    target_include_directories(xiaotai_theme_compact PUBLIC include)
    target_link_libraries(xiaotai_theme_compact PUBLIC ${requires} PRIVATE lvgl::lvgl)
else()
    add_library(xiaotai_theme_compact INTERFACE)
    target_include_directories(xiaotai_theme_compact INTERFACE include)
    target_link_libraries(xiaotai_theme_compact INTERFACE ${requires})
endif()
if(XIAOTAI_HOST_TESTS)
    add_subdirectory(test)
endif()
