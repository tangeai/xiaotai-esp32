# SPDX-License-Identifier: MIT
# theme_compact: the score, and the real theme drawing every view kind on a
# 368 x 448 display through the UI system: controls inside the screen, the
# keypad, a switch, a choice and a kept list scroll posting what they should.
set(ui_fixture "${CMAKE_CURRENT_SOURCE_DIR}/../../../xiaotai_ui/test")
xiaotai_host_test(theme_compact SOURCES compact_test.c "${ui_fixture}/ui_fake_board.cc"
                  LINK xiaotai_theme_compact lvgl::lvgl
                  INCLUDE "${ui_fixture}" "${ui_fixture}/../src" ROLES lvgl)
