// SPDX-License-Identifier: MIT
#include "lvgl.h"
#include "esp_heap_caps.h"
#include "multi_heap.h"
#include "ui_lvgl_mem.h"
#include "xiaotai/port/mem.h"

#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The heap: plain malloc, with nothing left while heap_full (a conversation
 * took it all). Built with a pool of 1 KB. */
static bool external, heap_full;
static unsigned heap_blocks;

static void check_caps(uint32_t caps)
{
    assert(caps == (MALLOC_CAP_8BIT | (external ? MALLOC_CAP_SPIRAM : MALLOC_CAP_INTERNAL)));
}

bool xiaotai_mem_has_external(void) { return external; }
void *xiaotai_mem_alloc(xiaotai_mem_kind_t kind, size_t size)
{
    assert(kind == XIAOTAI_MEM_BULK);
    void *const p = heap_full ? NULL : malloc(size);
    heap_blocks += p != NULL;
    return p;
}
void xiaotai_mem_free(void *ptr)
{
    if (!ptr) return;
    assert(heap_blocks);
    --heap_blocks;
    free(ptr);
}
void *heap_caps_realloc(void *ptr, size_t size, uint32_t caps)
{
    check_caps(caps);
    return heap_full || !size ? NULL : realloc(ptr, size);
}
void heap_caps_get_info(multi_heap_info_t *info, uint32_t caps)
{
    check_caps(caps);
    *info = (multi_heap_info_t){70, 30, 35, 65, 2, 3};
}
bool heap_caps_check_integrity(uint32_t caps, bool print_errors)
{
    check_caps(caps);
    assert(!print_errors);
    return !external;
}

/* The pool: blocks one after another in the region it was given, all of it
 * free again once the last block is back. Enough to see where blocks live. */
static struct multi_heap_info {
    uint8_t *start;
    size_t size, used, low_free, blocks;
    void *lock;
} fake;
static unsigned registered;

multi_heap_handle_t multi_heap_register(void *start, size_t size)
{
    ++registered;
    fake = (struct multi_heap_info){.start = start, .size = size, .low_free = size};
    return &fake;
}
void multi_heap_set_lock(multi_heap_handle_t heap, void *lock)
{
    assert(heap == &fake && lock);
    heap->lock = lock;
}
void *multi_heap_malloc(multi_heap_handle_t heap, size_t size)
{
    assert(heap == &fake);
    size = (size + 15U) & ~(size_t)15U;
    if (size > heap->size - heap->used) return NULL;
    void *const p = heap->start + heap->used;
    heap->used += size;
    ++heap->blocks;
    if (heap->size - heap->used < heap->low_free) heap->low_free = heap->size - heap->used;
    return p;
}
void *multi_heap_realloc(multi_heap_handle_t heap, void *p, size_t size)
{
    assert(heap == &fake && p && size);
    return NULL;
}
void multi_heap_free(multi_heap_handle_t heap, void *p)
{
    assert(heap == &fake && (uint8_t *)p >= heap->start && (uint8_t *)p < heap->start + heap->size && heap->blocks);
    if (!--heap->blocks) heap->used = 0;
}
void multi_heap_get_info(multi_heap_handle_t heap, multi_heap_info_t *info)
{
    assert(heap == &fake);
    *info = (multi_heap_info_t){.total_free_bytes = heap->size - heap->used, .total_allocated_bytes = heap->used,
        .largest_free_block = heap->size - heap->used, .minimum_free_bytes = heap->low_free,
        .allocated_blocks = heap->blocks, .free_blocks = 1};
}
bool multi_heap_check(multi_heap_handle_t heap, bool print_errors)
{
    assert(heap == &fake && !print_errors);
    return true;
}

static bool in_pool(const void *p)
{
    return fake.start && (const uint8_t *)p >= fake.start && (const uint8_t *)p < fake.start + fake.size;
}

typedef struct {
    size_t pool, live, peak, spilled;
    unsigned spills, failed;
} words_t;

static words_t report(void)
{
    char words[192];
    ui_lvgl_mem_report(words, sizeof(words));
    words_t w;
    size_t free_now, low, biggest;
    const int n = sscanf(words, "pool=%zu free=%zu low=%zu biggest=%zu live=%zu peak=%zu spilled=%zu spills=%u failed=%u",
                         &w.pool, &free_now, &low, &biggest, &w.live, &w.peak, &w.spilled, &w.spills, &w.failed);
    assert(n == 9);
    return w;
}

/* With external RAM LVGL lives in the heap and keeps no pool. */
static void with_external(void)
{
    external = true;
    lv_mem_init();
    assert(!registered && !heap_blocks);
    char *p = lv_malloc_core(4);
    assert(p && heap_blocks == 1);
    memcpy(p, "a1b", 4);
    char *const grown = lv_realloc_core(p, 12);   /* within the block's step */
    assert(grown == p && !memcmp(p, "a1b", 4));
    p = lv_realloc_core(p, 64);
    assert(p && !memcmp(p, "a1b", 4));
    memset(p, 0x5a, 64);
    p = lv_realloc_core(p, 4000);
    assert(p && p[63] == 0x5a && (uintptr_t)p % _Alignof(max_align_t) == 0);
    memset(p, 0x3c, 4000);
    assert(!lv_realloc_core(p, SIZE_MAX) && p[3999] == 0x3c);
    lv_mem_monitor_t metrics;
    lv_mem_monitor_core(&metrics);
    assert(metrics.free_cnt == 3 && metrics.total_size == 100 && metrics.free_size == 70 &&
        metrics.free_biggest_size == 35 && metrics.used_cnt == 2 && metrics.max_used == 35 &&
        metrics.used_pct == 30 && metrics.frag_pct == 50);
    assert(lv_mem_test_core() == LV_RESULT_INVALID);
    const words_t w = report();
    assert(!w.pool && w.live && !w.spills && w.failed == 1);
    lv_free_core(p);
    assert(!heap_blocks && !report().live);
    lv_mem_deinit();
}

/* Without it LVGL takes a pool while the heap is whole, and draws on when a
 * conversation has taken the rest. */
static void without_external(void)
{
    external = false;
    const words_t before = report();                /* the counters run on from the first case */
    lv_mem_init();
    assert(registered == 1 && heap_blocks == 1 && fake.size == 1024 && fake.lock);
    heap_full = true;
    char *p = lv_malloc_core(100);
    assert(p && in_pool(p));
    memcpy(p, "a1b", 4);
    p = lv_realloc_core(p, 300);                    /* no room in place: moves within the pool */
    assert(p && in_pool(p) && !memcmp(p, "a1b", 4));
    char *q = lv_malloc_core(400);
    assert(q && in_pool(q));
    memset(q, 0x5a, 400);
    assert(!lv_malloc_core(200));                   /* the pool is full, and so is the heap */
    /* Once the heap has room again, what the pool cannot hold goes there. */
    heap_full = false;
    char *const r = lv_malloc_core(200);
    assert(r && !in_pool(r) && heap_blocks == 2);
    q = lv_realloc_core(q, 600);
    assert(q && !in_pool(q) && q[399] == 0x5a && heap_blocks == 3);
    words_t w = report();
    assert(w.pool == 1024 && w.live && w.peak >= w.live && w.spilled && w.spilled < w.live && w.spills == 2 &&
           w.failed == before.failed + 1);
    lv_free_core(r);
    lv_free_core(q);
    lv_free_core(p);
    w = report();
    assert(heap_blocks == 1 && !fake.blocks && !w.live && !w.spilled && w.peak);
    /* LVGL starts again on the same pool. */
    lv_mem_deinit();
    lv_mem_init();
    assert(registered == 1 && heap_blocks == 1);
    lv_mem_monitor_t metrics;
    lv_mem_monitor_core(&metrics);
    assert(metrics.total_size == 1024 && metrics.free_size == 1024 && metrics.max_used == 1024 - fake.low_free);
    assert(lv_mem_test_core() == LV_RESULT_OK);
}

int main(void)
{
    with_external();
    without_external();
    return 0;
}
