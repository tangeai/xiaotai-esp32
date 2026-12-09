# SPDX-License-Identifier: MIT
find_package(Python3 REQUIRED COMPONENTS Interpreter)
xiaotai_host_test(board_c6_amoled_parts SOURCES board_test.cc LINK xiaotai_board ${parts}
                  INCLUDE "${generated}" "${XIAOTAI_ROOT}/sdk/parts/xiaotai_part_panel_spi/host")
foreach(symbol xiaotai_i2c_create xiaotai_pca9557_create xiaotai_line_gpio_input xiaotai_button_create
               xiaotai_panel_spi_create xiaotai_touch_cst816_create xiaotai_display_create
               xiaotai_es8311_create xiaotai_audio_device_create)
    target_link_options(board_c6_amoled_parts PRIVATE "LINKER:--wrap=${symbol}")
endforeach()
add_test(NAME board_c6_amoled_manifest COMMAND "${Python3_EXECUTABLE}" -B
         "${CMAKE_CURRENT_SOURCE_DIR}/compare_manifest.py" "${manifest}" $<TARGET_FILE:board_c6_amoled_parts>)
foreach(case wiring display)
    add_test(NAME board_c6_amoled_${case} COMMAND board_c6_amoled_parts ${case})
endforeach()
