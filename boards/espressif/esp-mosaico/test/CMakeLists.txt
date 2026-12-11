# SPDX-License-Identifier: MIT
find_package(Python3 REQUIRED COMPONENTS Interpreter)
xiaotai_host_test(board_mosaico_parts SOURCES board_test.cc LINK xiaotai_board ${parts}
                  INCLUDE "${generated}")
foreach(symbol xiaotai_mem_has_external xiaotai_usb_console_start xiaotai_launcher_start
               xiaotai_i2c_create xiaotai_line_gpio_soft_start xiaotai_button_create
               xiaotai_panel_spi_create xiaotai_touch_cst92xx_create xiaotai_display_create
               xiaotai_es8311_create xiaotai_audio_device_create)
    target_link_options(board_mosaico_parts PRIVATE "LINKER:--wrap=${symbol}")
endforeach()
add_test(NAME board_mosaico_manifest COMMAND "${Python3_EXECUTABLE}" -B
         "${CMAKE_CURRENT_SOURCE_DIR}/compare_manifest.py" "${manifest}" $<TARGET_FILE:board_mosaico_parts>)
add_test(NAME board_mosaico_layout COMMAND "${Python3_EXECUTABLE}" -B
         "${CMAKE_CURRENT_SOURCE_DIR}/layout_contract.py" "${CMAKE_CURRENT_SOURCE_DIR}/../partitions.csv")
foreach(case wiring wiring-v1.0)
    add_test(NAME board_mosaico_${case} COMMAND board_mosaico_parts ${case})
endforeach()
