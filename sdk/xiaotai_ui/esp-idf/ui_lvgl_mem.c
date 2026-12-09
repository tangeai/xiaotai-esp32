// SPDX-License-Identifier: MIT
#include "lvgl.h"
#include "ui_lvgl_mem.h"

#include <inttypes.h>
#include <stdio.h>

#if defined(ESP_PLATFORM) && LV_USE_STDLIB_MALLOC != LV_STDLIB_CUSTOM
#error Native XiaoTai LVGL requires CONFIG_LV_USE_CUSTOM_MALLOC=y
#endif

#if LV_USE_STDLIB_MALLOC == LV_STDLIB_CUSTOM
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "multi_heap.h"
#include "xiaotai/port/mem.h"

#ifndef CONFIG_XIAOTAI_UI_LVGL_RESERVE_KB
#define CONFIG_XIAOTAI_UI_LVGL_RESERVE_KB 0
#endif

static uint32_t bulk_caps(void)
{
    return MALLOC_CAP_8BIT | (xiaotai_mem_has_external() ? MALLOC_CAP_SPIRAM : MALLOC_CAP_INTERNAL);
}

/* Without external RAM LVGL shares internal RAM with everything else, and a
 * call or a conversation may take the last byte of it; LVGL ends the program
 * when an allocation fails (the buffer a letter is drawn in, say). Its memory
 * then comes from a pool taken once, while the heap is whole, and from the
 * heap only when the pool is full. The pool stays when LVGL shuts down: a
 * display that opens later may find no room for it any more. */
static struct {
    multi_heap_handle_t heap;
    uint8_t *start;
    size_t bytes;
    size_t live, peak;          /* LVGL's blocks wherever they are, headers included */
    size_t spilled;             /* of those, in the heap although there is a pool */
    uint32_t spills, failed;
} pool;
static portMUX_TYPE pool_lock = portMUX_INITIALIZER_UNLOCKED;

void lv_mem_init(void)
{
    if (pool.heap || xiaotai_mem_has_external() || !CONFIG_XIAOTAI_UI_LVGL_RESERVE_KB) return;
    const size_t bytes = (size_t)CONFIG_XIAOTAI_UI_LVGL_RESERVE_KB * 1024U;
    uint8_t *const start = xiaotai_mem_alloc(XIAOTAI_MEM_BULK, bytes);
    const multi_heap_handle_t heap = start ? multi_heap_register(start, bytes) : NULL;
    if (!heap) {
        xiaotai_mem_free(start);
        return;
    }
    multi_heap_set_lock(heap, &pool_lock);
    pool.start = start;
    pool.bytes = bytes;
    pool.heap = heap;
}
void lv_mem_deinit(void) {}
lv_mem_pool_t lv_mem_add_pool(void *memory, size_t bytes)
{
    (void)memory;
    (void)bytes;
    return NULL;
}
void lv_mem_remove_pool(lv_mem_pool_t pool_id) { (void)pool_id; }

/* LVGL grows a style by one property and a parent by one child at a time, and
 * every growth of a block in external RAM is worth a page full of drawing.
 * Blocks come in steps, and know their size, so most growths cost nothing. */
typedef union {
    size_t bytes;               /* behind the header */
    max_align_t align;
} block_t;

#define BLOCK_STEP 32U

static size_t rounded(size_t bytes)
{
    const size_t step = bytes > 1024U ? sizeof(block_t) : BLOCK_STEP;
    return bytes > SIZE_MAX - step - sizeof(block_t) ? 0 : (bytes + sizeof(block_t) + step - 1U) / step * step;
}

static bool pooled(const block_t *block)
{
    return pool.heap && (const uint8_t *)block >= pool.start && (const uint8_t *)block < pool.start + pool.bytes;
}

static void counted(const block_t *block, bool taken)
{
    const size_t total = block->bytes + sizeof(*block);
    const bool spilled = pool.heap && !pooled(block);
    portENTER_CRITICAL(&pool_lock);
    if (taken) {
        pool.live += total;
        if (pool.live > pool.peak) pool.peak = pool.live;
        if (spilled) {
            pool.spilled += total;
            ++pool.spills;
        }
    } else {
        pool.live -= total;
        if (spilled) pool.spilled -= total;
    }
    portEXIT_CRITICAL(&pool_lock);
}

static void *opened(block_t *block, size_t total)
{
    if (!block) {
        portENTER_CRITICAL(&pool_lock);
        ++pool.failed;
        portEXIT_CRITICAL(&pool_lock);
        return NULL;
    }
    block->bytes = total - sizeof(*block);
    counted(block, true);
    return block + 1;
}

void *lv_malloc_core(size_t bytes)
{
    const size_t total = rounded(bytes);
    block_t *block = total && pool.heap ? multi_heap_malloc(pool.heap, total) : NULL;
    if (!block && total) block = xiaotai_mem_alloc(XIAOTAI_MEM_BULK, total);
    return opened(block, total);
}

void lv_free_core(void *ptr)
{
    if (!ptr) return;
    block_t *const block = (block_t *)ptr - 1;
    counted(block, false);
    if (pooled(block)) multi_heap_free(pool.heap, block);
    else xiaotai_mem_free(block);
}

void *lv_realloc_core(void *ptr, size_t bytes)
{
    if (!ptr) return lv_malloc_core(bytes);
    block_t *const block = (block_t *)ptr - 1;
    if (bytes && bytes <= block->bytes && block->bytes - bytes < 4U * BLOCK_STEP) return ptr;
    const size_t total = rounded(bytes);
    if (!total) return opened(NULL, 0);
    const size_t kept = block->bytes < bytes ? block->bytes : bytes;
    const bool in_pool = pooled(block);
    counted(block, false);
    block_t *const grown = in_pool ? multi_heap_realloc(pool.heap, block, total)
                                   : heap_caps_realloc(block, total, bulk_caps());
    if (grown) return opened(grown, total);
    counted(block, true);
    /* No room where the block is: it moves, between the pool and the heap. */
    void *const moved = lv_malloc_core(bytes);
    if (!moved) return NULL;
    memcpy(moved, ptr, kept);
    lv_free_core(ptr);
    return moved;
}

void lv_mem_monitor_core(lv_mem_monitor_t *out)
{
    multi_heap_info_t heap;
    if (pool.heap) multi_heap_get_info(pool.heap, &heap);
    else heap_caps_get_info(&heap, bulk_caps());
    *out = (lv_mem_monitor_t){.total_size = heap.total_free_bytes + heap.total_allocated_bytes,
        .free_cnt = heap.free_blocks, .free_size = heap.total_free_bytes,
        .free_biggest_size = heap.largest_free_block, .used_cnt = heap.allocated_blocks,
        .max_used = heap.total_free_bytes + heap.total_allocated_bytes - heap.minimum_free_bytes};
    if (out->total_size) out->used_pct = (uint8_t)((uint64_t)heap.total_allocated_bytes * 100U / out->total_size);
    if (out->free_size) out->frag_pct = (uint8_t)(100U - (uint64_t)out->free_biggest_size * 100U / out->free_size);
}

lv_result_t lv_mem_test_core(void)
{
    const bool whole = (!pool.heap || multi_heap_check(pool.heap, false)) &&
                       heap_caps_check_integrity(bulk_caps(), false);
    return whole ? LV_RESULT_OK : LV_RESULT_INVALID;
}

void ui_lvgl_mem_report(char *words, size_t capacity)
{
    if (!words || !capacity) return;
    multi_heap_info_t heap = {0};
    if (pool.heap) multi_heap_get_info(pool.heap, &heap);
    portENTER_CRITICAL(&pool_lock);
    const size_t live = pool.live, peak = pool.peak, spilled = pool.spilled;
    const uint32_t spills = pool.spills, failed = pool.failed;
    portEXIT_CRITICAL(&pool_lock);
    (void)snprintf(words, capacity, "pool=%zu free=%zu low=%zu biggest=%zu live=%zu peak=%zu spilled=%zu spills=%" PRIu32
                   " failed=%" PRIu32, pool.bytes, heap.total_free_bytes, heap.minimum_free_bytes, heap.largest_free_block,
                   live, peak, spilled, spills, failed);
}
#else
void ui_lvgl_mem_report(char *words, size_t capacity)
{
    if (words && capacity) words[0] = '\0';
}
#endif
