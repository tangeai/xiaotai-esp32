// SPDX-License-Identifier: MIT
/* The compact Mini profile (tirtc_idle_stack.c) gives the RTC stack's task
 * queue 2048 bytes; where the build tells the stack's threads apart
 * (tirtc_thread_stack.c) a product can give it less than the package's 8 KB
 * (stack_queue_thread_bytes), and only then is a renewal handed over here.
 * About once an hour the queue renews the signalling token
 * (svc_refresh_signal_token: an HTTP request with a name lookup), which took
 * 2608 bytes of the queue's stack on the bench; a queue that large for good
 * leaves an inbound call short of internal RAM. So the queue hands the
 * refresh to a short-lived task with a stack of its own and waits for it; the
 * task and its stack go back to the heap when it ends. The queue runs an item
 * without holding its own lock, so the helper cannot wait on the queue.
 * While internal RAM is short (an inbound call holds most of it) the refresh
 * reports a transport failure instead, and the RTC stack tries again a second
 * later. */
#include <stdint.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#if XIAOTAI_TIRTC_THREAD_ROLES
#include "tirtc_thread_stack.h"
#endif
#include "xiaotai/port/log.h"
#include "xiaotai/port/mem.h"

#define TAG "transport"

enum {
    /* The refresh used 2256 bytes of it on the bench, its log line included. */
    HELPER_STACK_BYTES = 4096,
    /* Internal RAM left free after the helper's stack. An inbound call runs
     * with about 10 KiB free, an AI conversation or an outbound call with
     * 20 KiB and more (ESP32-C3 Mini). Where internal RAM counts the RTC
     * memory (about 14 KiB unused on ESP32-C6), a renewal goes ahead sooner. */
    RESERVE_BYTES = 16384,
    /* Negative: the RTC stack retries in a second (positive codes are HTTP). */
    DEFERRED = -1,
};

extern int __real_svc_refresh_signal_token(void *config, void *token, void *out, int out_size, void *expires);
int __wrap_svc_refresh_signal_token(void *config, void *token, void *out, int out_size, void *expires);

/* Only the queue task hands a refresh over, one at a time. */
static StaticSemaphore_t s_done_memory;
static SemaphoreHandle_t s_done;
static struct {
    void *config, *token, *out, *expires;
    int out_size, result;
    unsigned deferred;
    size_t free_before;
} s_call;

static void refresh_task(void *unused)
{
    (void)unused;
    s_call.result = __real_svc_refresh_signal_token(s_call.config, s_call.token, s_call.out, s_call.out_size,
                                                    s_call.expires);
    const unsigned spare = (unsigned)uxTaskGetStackHighWaterMark(NULL) * (unsigned)sizeof(StackType_t);
    XIAOTAI_LOGI(TAG, "token refresh rc=%d stack=%u/%u deferred=%u free=%u", s_call.result,
                 (unsigned)HELPER_STACK_BYTES - spare, (unsigned)HELPER_STACK_BYTES, s_call.deferred,
                 (unsigned)s_call.free_before);
    xSemaphoreGive(s_done);
    vTaskDelete(NULL);
}

__attribute__((noinline, noclone))
int __wrap_svc_refresh_signal_token(void *config, void *token, void *out, int out_size, void *expires)
{
    const char *name = pcTaskGetName(NULL);
    if (!name || strcmp(name, "tg_taskq"))
        return __real_svc_refresh_signal_token(config, token, out, out_size, expires);
#if XIAOTAI_TIRTC_THREAD_ROLES
    if (!xt_tirtc_queue_compact()) return __real_svc_refresh_signal_token(config, token, out, out_size, expires);
#endif

    if (!s_done) s_done = xSemaphoreCreateBinaryStatic(&s_done_memory);
    xiaotai_mem_stats_t mem;
    xiaotai_mem_stats(XIAOTAI_MEM_INTERNAL, &mem);
    s_call.config = config;
    s_call.token = token;
    s_call.out = out;
    s_call.out_size = out_size;
    s_call.expires = expires;
    s_call.free_before = mem.free;
    /* No line on the way out: printing needs more than this stack has left. */
    if (!s_done || mem.largest_block < HELPER_STACK_BYTES ||
            mem.free < (size_t)HELPER_STACK_BYTES + RESERVE_BYTES ||
            xTaskCreatePinnedToCore(refresh_task, "tg_refresh", HELPER_STACK_BYTES, NULL,
                                    uxTaskPriorityGet(NULL), NULL, 0) != pdPASS) {
        if (s_call.deferred != UINT32_MAX) ++s_call.deferred;
        return DEFERRED;
    }
    xSemaphoreTake(s_done, portMAX_DELAY);
    s_call.deferred = 0;
    return s_call.result;
}
