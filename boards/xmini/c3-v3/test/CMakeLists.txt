# SPDX-License-Identifier: MIT
find_package(Python3 REQUIRED COMPONENTS Interpreter)
xiaotai_host_test(board_xmini_parts SOURCES board_test.cc LINK xiaotai_board ${parts}
                 INCLUDE "${generated}"
                 "${CMAKE_CURRENT_SOURCE_DIR}/../../../../sdk/parts/xiaotai_part_audio/src"
                 "${CMAKE_CURRENT_SOURCE_DIR}/../../../../sdk/parts/xiaotai_part_audio/host"
                 "${CMAKE_CURRENT_SOURCE_DIR}/../../../../sdk/parts/xiaotai_part_panel_ssd1306/host")
foreach(symbol xiaotai_line_gpio_output xiaotai_line_gpio_input xiaotai_i2c_create xiaotai_i2c_probe
               xiaotai_es8311_create xiaotai_audio_device_create xiaotai_panel_ssd1306_create
               xiaotai_display_create xiaotai_button_create xiaotai_xmini_vdd_spi_as_gpio)
    target_link_options(board_xmini_parts PRIVATE "LINKER:--wrap=${symbol}")
endforeach()
add_test(NAME board_xmini_manifest COMMAND "${Python3_EXECUTABLE}" -B
         "${CMAKE_CURRENT_SOURCE_DIR}/compare_manifest.py" "${manifest}" $<TARGET_FILE:board_xmini_parts>)
foreach(step RANGE 1 10)
    add_test(NAME board_xmini_failure_${step} COMMAND board_xmini_parts ${step})
endforeach()
foreach(case missing_codec missing_panel alternate_addresses wrong_codec original_wiring audio_partial_start audio_close_failure)
    add_test(NAME board_xmini_${case} COMMAND board_xmini_parts ${case})
endforeach()
