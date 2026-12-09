// SPDX-License-Identifier: MIT
#pragma once
#include <stddef.h>

/* How LVGL's memory stands, one line: the pool kept for it on a board without
 * external RAM (its size, free bytes now and at the lowest, largest free
 * block), LVGL's blocks wherever they are (now and at the most), and those
 * that had to go to the heap because the pool was full. "" where LVGL has an
 * allocator of its own. Callable from any task. */
void ui_lvgl_mem_report(char *words, size_t capacity);
