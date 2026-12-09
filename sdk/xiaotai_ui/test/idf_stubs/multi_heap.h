#pragma once
#include <stdbool.h>
#include <stddef.h>
typedef struct {
    size_t total_free_bytes, total_allocated_bytes, largest_free_block, minimum_free_bytes;
    size_t allocated_blocks, free_blocks;
} multi_heap_info_t;
typedef struct multi_heap_info *multi_heap_handle_t;
multi_heap_handle_t multi_heap_register(void *start, size_t size);
void multi_heap_set_lock(multi_heap_handle_t heap, void *lock);
void *multi_heap_malloc(multi_heap_handle_t heap, size_t size);
void *multi_heap_realloc(multi_heap_handle_t heap, void *p, size_t size);
void multi_heap_free(multi_heap_handle_t heap, void *p);
void multi_heap_get_info(multi_heap_handle_t heap, multi_heap_info_t *info);
bool multi_heap_check(multi_heap_handle_t heap, bool print_errors);
