// SPDX-License-Identifier: MIT
/* Roles of the RTC stack's threads (esp-idf/tirtc_thread_stack.c): the two
 * TiRtcStart creates on the starting task are the listener's, signaling
 * first; every other "rtc_thread" carries an outbound link. Each role gets
 * the size the start gave it, or the package's when that is 0. The task
 * queue ("tg_taskq") the start creates gets its own size; when that is less
 * than the package asks for, the queue counts as compact. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tirtc_thread_stack.h"

typedef void (*routine_t)(void *arg);
int freertos_ThreadCreateWithStackSize(void *handle, routine_t routine, void *arg, int stack_size, const char *name);
int fixture_thread_create(void *handle, routine_t routine, void *arg, int stack_size, const char *name);

static char task_a, task_b;
static TaskHandle_t current = &task_a;
static struct {
    unsigned calls;
    int stack;
    const char *name;
    routine_t routine;
    void *arg, *handle;
    int result;
} seen = {.result = 1};

TaskHandle_t xTaskGetCurrentTaskHandle(void) { return current; }

int fixture_thread_create(void *handle, routine_t routine, void *arg, int stack_size, const char *name)
{
    ++seen.calls;
    seen.stack = stack_size;
    seen.name = name;
    seen.routine = routine;
    seen.arg = arg;
    seen.handle = handle;
    return seen.result;
}

static void routine(void *arg) { (void)arg; }
static int arg_value;
static void *handle_slot;

static int create(const char *name, int stack)
{
    return freertos_ThreadCreateWithStackSize(&handle_slot, routine, &arg_value, stack, name);
}

static void expect(const char *name, int stack)
{
    assert(seen.name && strcmp(seen.name, name) == 0);
    assert(seen.stack == stack);
    assert(seen.routine == routine && seen.arg == &arg_value && seen.handle == &handle_slot);
}

int main(void)
{
    /* Before any start: an outbound link's thread, the package's size. */
    assert(create("rtc_thread", 8192) == 1);
    expect("rtc_outbound", 8192);

    /* A start on task A with all four sizes. */
    xt_tirtc_threads_start(6144, 12288, 10240, 4096);
    assert(create("rtc_thread", 8192) == 1);
    expect("rtc_signal", 6144);
    /* Another task's thread during the start window is an outbound link's. */
    current = &task_b;
    assert(create("rtc_thread", 8192) == 1);
    expect("rtc_outbound", 10240);
    current = &task_a;
    assert(create("rtc_thread", 8192) == 1);
    expect("rtc_inbound", 12288);
    /* The start's task queue: the product's size, smaller than asked. */
    assert(!xt_tirtc_queue_compact());
    assert(create("tg_taskq", 8192) == 1);
    expect("tg_taskq", 4096);
    assert(xt_tirtc_queue_compact());
    /* A queue another task creates, and other threads, pass through. */
    current = &task_b;
    assert(create("tg_taskq", 8192) == 1);
    expect("tg_taskq", 8192);
    current = &task_a;
    assert(freertos_ThreadCreateWithStackSize(&handle_slot, routine, &arg_value, 4096, NULL) == 1);
    assert(seen.name == NULL && seen.stack == 4096);
    /* A third thread within the start is not the listener's. */
    assert(create("rtc_thread", 8192) == 1);
    expect("rtc_outbound", 10240);
    xt_tirtc_threads_started();

    /* After the start: outbound connects on the starting task. */
    assert(create("rtc_thread", 8192) == 1);
    expect("rtc_outbound", 10240);
    /* A failed creation is passed back as it is. */
    seen.result = 0;
    assert(create("rtc_thread", 8192) == 0);
    expect("rtc_outbound", 10240);
    seen.result = 1;

    /* A restart without sizes: the package's size everywhere, and the
     * listener's threads are counted afresh. */
    xt_tirtc_threads_start(0, 0, 0, 0);
    assert(create("rtc_thread", 32768) == 1);
    expect("rtc_signal", 32768);
    assert(create("tg_taskq", 8192) == 1);
    expect("tg_taskq", 8192);
    assert(!xt_tirtc_queue_compact());
    assert(create("rtc_thread", 32768) == 1);
    expect("rtc_inbound", 32768);
    xt_tirtc_threads_started();
    assert(create("rtc_thread", 32768) == 1);
    expect("rtc_outbound", 32768);

    /* Each role on its own: a size left at 0 keeps the package's, a size
     * smaller than the package's is the product's call. */
    xt_tirtc_threads_start(0, 9216, 0, 8192);
    assert(create("rtc_thread", 32768) == 1);
    expect("rtc_signal", 32768);
    assert(create("rtc_thread", 32768) == 1);
    expect("rtc_inbound", 9216);
    /* The package's own size again: not compact. */
    assert(create("tg_taskq", 8192) == 1);
    expect("tg_taskq", 8192);
    assert(!xt_tirtc_queue_compact());
    xt_tirtc_threads_started();
    assert(create("rtc_thread", 32768) == 1);
    expect("rtc_outbound", 32768);

    /* The smallest queue a product can set. */
    xt_tirtc_threads_start(0, 0, 0, 2048);
    assert(create("tg_taskq", 8192) == 1);
    expect("tg_taskq", 2048);
    assert(xt_tirtc_queue_compact());
    xt_tirtc_threads_started();
    assert(seen.calls == 19U);
    return 0;
}
