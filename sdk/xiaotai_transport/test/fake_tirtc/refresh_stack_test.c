// SPDX-License-Identifier: MIT
/* On the queue task with room to spare, the token refresh runs in a helper
 * task with its own stack and the queue waits for it; elsewhere it runs in
 * place; short of RAM it is deferred with a negative code. Built with the
 * thread roles (XIAOTAI_TIRTC_THREAD_ROLES), only a compact queue hands it
 * over. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "freertos/semphr.h"
#include "freertos/task.h"
#include "refresh_stack_svc.h"
#include "xiaotai/port/mem.h"

static const char *task_name = "tg_taskq";
static size_t heap_free = 80000, heap_largest = 40000;
static bool create_fails, given;
static unsigned created, deleted, semaphores, takes;
static uint32_t created_bytes;
static UBaseType_t created_priority;
static const char *created_name;

char *pcTaskGetName(TaskHandle_t task) { return task ? NULL : (char *)task_name; }
UBaseType_t uxTaskPriorityGet(TaskHandle_t task) { assert(!task); return 9; }
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t task) { assert(!task); return 1500; }
void vTaskDelete(TaskHandle_t task) { assert(!task); ++deleted; }
bool xiaotai_log_enabled(uint8_t level, const char *tag) { (void)level; (void)tag; return false; }
bool refresh_on_borrowed_now(void) { return !strcmp(task_name, "tg_refresh"); }
#if XIAOTAI_TIRTC_THREAD_ROLES
static bool queue_compact = true;
bool xt_tirtc_queue_compact(void) { return queue_compact; }
#endif

void xiaotai_mem_stats(xiaotai_mem_kind_t kind, xiaotai_mem_stats_t *stats)
{
    assert(kind == XIAOTAI_MEM_INTERNAL);
    *stats = (xiaotai_mem_stats_t){.free = heap_free, .largest_block = heap_largest};
}

SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t *memory)
{
    ++semaphores;
    return memory;
}

BaseType_t xSemaphoreGive(SemaphoreHandle_t semaphore)
{
    assert(semaphore && !given);
    given = true;
    return pdPASS;
}

BaseType_t xSemaphoreTake(SemaphoreHandle_t semaphore, TickType_t wait)
{
    assert(semaphore && wait == portMAX_DELAY && given);
    given = false;
    ++takes;
    return pdPASS;
}

/* Runs the helper at once, as the queue task would see it after waiting. */
BaseType_t xTaskCreatePinnedToCore(TaskFunction_t code, const char *name, uint32_t bytes, void *arg,
                                 UBaseType_t priority, TaskHandle_t *handle, BaseType_t core)
{
    (void)handle;
    (void)core;
    if (create_fails) return 0;
    ++created;
    created_name = name;
    created_bytes = bytes;
    created_priority = priority;
    const char *caller = task_name;
    task_name = name;
    code(arg);
    task_name = caller;
    return pdPASS;
}

static int call(void)
{
    static int config, expires;
    static char token[8], out[256];
    const unsigned before = refresh_seen.calls;
    const int rc = svc_refresh_signal_token(&config, token, out, (int)sizeof(out), &expires);
    if (refresh_seen.calls != before) {
        assert(refresh_seen.args[0] == &config && refresh_seen.args[1] == token);
        assert(refresh_seen.args[2] == out && refresh_seen.args[3] == &expires);
        assert(refresh_seen.out_size == (int)sizeof(out));
    }
    return rc;
}

int main(void)
{
    /* On the queue with room: a helper of the queue's priority runs it, the result comes back. */
    refresh_seen.result = 0;
    assert(call() == 0);
    assert(refresh_seen.calls == 1 && refresh_seen.on_borrowed);
    assert(created == 1 && deleted == 1 && takes == 1 && semaphores == 1);
    assert(!strcmp(created_name, "tg_refresh") && created_bytes == 4096 && created_priority == 9);
    refresh_seen.result = 503;
    assert(call() == 503);
    assert(refresh_seen.calls == 2 && created == 2 && deleted == 2 && takes == 2 && semaphores == 1);

    /* Another task (the start path runs on the transport worker): in place. */
    task_name = "xt_transport";
    refresh_seen.result = 7;
    assert(call() == 7);
    assert(refresh_seen.calls == 3 && !refresh_seen.on_borrowed && created == 2);
    task_name = "tg_taskq";

    /* Short of RAM, as during an inbound call, or no helper: deferred. */
    heap_free = 4096 + 16384 - 1;
    assert(call() == -1);
    heap_free = 80000;
    heap_largest = 4095;
    assert(call() == -1);
    heap_largest = 40000;
    create_fails = true;
    assert(call() == -1);
    create_fails = false;
    assert(refresh_seen.calls == 3 && created == 2 && takes == 2 && !given);

    /* Room again: the next try goes through. */
    refresh_seen.result = 0;
    assert(call() == 0);
    assert(refresh_seen.calls == 4 && refresh_seen.on_borrowed && created == 3 && deleted == 3 && takes == 3);
#if XIAOTAI_TIRTC_THREAD_ROLES
    /* A queue with the package's own size runs it in place. */
    queue_compact = false;
    refresh_seen.result = 0;
    assert(call() == 0);
    assert(refresh_seen.calls == 5 && !refresh_seen.on_borrowed && created == 3 && takes == 3);
#endif
    return 0;
}
