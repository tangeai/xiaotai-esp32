# SPDX-License-Identifier: MIT
xiaotai_host_test(board_lcdwiki_parts SOURCES board_test.cc LINK xiaotai_board ${parts})
add_test(NAME board_lcdwiki_no_touch COMMAND board_lcdwiki_parts absent)
