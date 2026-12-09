// SPDX-License-Identifier: MIT
/* The RTC stack's threads by role. The package's own setting
 * (tgtrp_set_thread_stack_size, from stack_thread_bytes) gives every thread
 * one size, but they do not need the same: a thread that carries links also
 * runs ICE and the relay (TURN) path, deeper than the listener's signaling.
 * On 12-08 an inbound live view on ESP32-C6 overflowed the 8 KB thread shared
 * by inbound links by about 100 bytes in the relay lookup, while signaling
 * never used more than about 4 KB of its 8 KB.
 *
 * The package starts every thread through its platform layer,
 * freertos_ThreadCreateWithStackSize; the link wraps that call (the package
 * itself is untouched) and changes only the threads it names "rtc_thread":
 *   - TiRtcStart creates the listener's on the calling task (the engine's
 *     worker): first the one for signaling, then the one every inbound link
 *     shares;
 *   - any other carries one link of its own (an outbound connect, or an
 *     inbound link where the listener has no shared thread).
 * Each role gets the size the start gave it, when the product sets one. The
 * new names say the role in task lists: rtc_signal, rtc_inbound,
 * rtc_outbound.
 *
 * TiRtcStart also creates the package's task queue ("tg_taskq", 8 KB asked),
 * which runs nothing but the renewal of the signalling token, about once an
 * hour. On ESP32-C6 the queue used 344 bytes in 40 minutes of every session
 * kind; the renewal itself needs about 2.6 KB. A product can give the queue
 * less (stack_queue_thread_bytes); then tirtc_refresh_stack.c runs each
 * renewal on a short-lived task of its own.
 *
 * Diagnostic builds (option XIAOTAI_TRANSPORT_MEMTRACE) also start each of
 * these threads through a trampoline that keeps, per role, the lowest free
 * stack a thread left when it ended, and count the relay path's entries with
 * how deep in the stack they came; AT+MEMTRACE prints both. */
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tirtc_thread_stack.h"
#include "xiaotai/transport_config.h"

typedef void (*xt_thread_routine_t)(void *arg);

int __real_freertos_ThreadCreateWithStackSize(void *handle, xt_thread_routine_t routine, void *arg, int stack_size,
                                              const char *name);
int __wrap_freertos_ThreadCreateWithStackSize(void *handle, xt_thread_routine_t routine, void *arg, int stack_size,
                                              const char *name);

static const char *const s_names[XT_RTC_THREAD_ROLES] = {"rtc_signal", "rtc_inbound", "rtc_outbound"};

/* Written by the starting task; read by whichever task the package creates a
 * thread on. */
static _Atomic(TaskHandle_t) s_starter;
static atomic_uint s_started;
static atomic_uint_least32_t s_bytes[XT_RTC_THREAD_ROLES];
static atomic_uint_least32_t s_queue_bytes;
static atomic_bool s_queue_compact;

#if XIAOTAI_TRANSPORT_MEMTRACE
static void stats_ready(void);
#endif

void xt_tirtc_threads_start(uint32_t signal_bytes, uint32_t inbound_bytes, uint32_t outbound_bytes,
                            uint32_t queue_bytes)
{
#if XIAOTAI_TRANSPORT_MEMTRACE
    stats_ready();
#endif
    atomic_store(&s_bytes[XT_RTC_THREAD_SIGNAL], signal_bytes);
    atomic_store(&s_bytes[XT_RTC_THREAD_INBOUND], inbound_bytes);
    atomic_store(&s_bytes[XT_RTC_THREAD_OUTBOUND], outbound_bytes);
    atomic_store(&s_queue_bytes, queue_bytes);
    atomic_store(&s_started, 0U);
    atomic_store(&s_starter, xTaskGetCurrentTaskHandle());
}

void xt_tirtc_threads_started(void) { atomic_store(&s_starter, (TaskHandle_t)NULL); }

bool xt_tirtc_queue_compact(void) { return atomic_load(&s_queue_compact); }

static xt_rtc_thread_role_t new_thread_role(void)
{
    if (atomic_load(&s_starter) == xTaskGetCurrentTaskHandle()) {
        const unsigned order = atomic_fetch_add(&s_started, 1U);
        if (order == 0U) return XT_RTC_THREAD_SIGNAL;
        if (order == 1U) return XT_RTC_THREAD_INBOUND;
    }
    return XT_RTC_THREAD_OUTBOUND;
}

#if XIAOTAI_TRANSPORT_MEMTRACE
#include <inttypes.h>
#include <stdio.h>

#include "memtrace.h"
#include "xiaotai/port/os.h"

#define THREAD_SLOTS 8U
#define ROLE_OTHER XT_RTC_THREAD_ROLES /* relay entries on a thread not started here */

typedef struct {
    xt_thread_routine_t routine;
    void *arg;
    TaskHandle_t task;
    uintptr_t top; /* the trampoline's frame: depths are counted from here */
    uint8_t role;
    bool used;
} thread_slot_t;

typedef struct {
    uint32_t created, ended, untracked;
    uint32_t stack;              /* size of the last one created */
    uint32_t ended_min_free;     /* lowest of the ended ones; UINT32_MAX: none */
    uint32_t relay_sends, relay_send_depth;   /* turn_agent_send */
    uint32_t relay_finds, relay_find_depth;   /* relay lookups from the ICE checklist */
} role_stats_t;

static xiaotai_critical_t s_lock;
static atomic_bool s_ready;
static thread_slot_t s_slots[THREAD_SLOTS];
static role_stats_t s_stats[XT_RTC_THREAD_ROLES + 1U];

static void stats_ready(void)
{
    if (atomic_load(&s_ready)) return;
    /* Called on the worker before its first TiRtcStart, before any of these
     * threads exists. */
    xiaotai_critical_init(&s_lock);
    for (unsigned i = 0; i <= XT_RTC_THREAD_ROLES; ++i) s_stats[i].ended_min_free = UINT32_MAX;
    atomic_store(&s_ready, true);
}

static void trampoline(void *ctx)
{
    thread_slot_t *slot = ctx;
    xiaotai_critical_enter(&s_lock);
    slot->task = xTaskGetCurrentTaskHandle();
    slot->top = (uintptr_t)__builtin_frame_address(0);
    const xt_thread_routine_t routine = slot->routine;
    void *arg = slot->arg;
    xiaotai_critical_exit(&s_lock);
    routine(arg);
    const uint32_t left = (uint32_t)uxTaskGetStackHighWaterMark(NULL) * (uint32_t)sizeof(StackType_t);
    xiaotai_critical_enter(&s_lock);
    role_stats_t *stats = &s_stats[slot->role];
    ++stats->ended;
    if (left < stats->ended_min_free) stats->ended_min_free = left;
    memset(slot, 0, sizeof(*slot));
    xiaotai_critical_exit(&s_lock);
}

static thread_slot_t *claim(xt_rtc_thread_role_t role, xt_thread_routine_t routine, void *arg)
{
    thread_slot_t *found = NULL;
    if (!atomic_load(&s_ready)) return NULL;
    xiaotai_critical_enter(&s_lock);
    for (unsigned i = 0; i < THREAD_SLOTS && !found; ++i) {
        if (s_slots[i].used) continue;
        found = &s_slots[i];
        *found = (thread_slot_t){.routine = routine, .arg = arg, .role = (uint8_t)role, .used = true};
    }
    if (!found) ++s_stats[role].untracked;
    xiaotai_critical_exit(&s_lock);
    return found;
}

static void created(xt_rtc_thread_role_t role, thread_slot_t *slot, int ok, int stack_size)
{
    if (!atomic_load(&s_ready)) return;
    xiaotai_critical_enter(&s_lock);
    if (ok) {
        ++s_stats[role].created;
        s_stats[role].stack = (uint32_t)stack_size;
    } else if (slot) {
        memset(slot, 0, sizeof(*slot));
    }
    xiaotai_critical_exit(&s_lock);
}

#if XIAOTAI_TIRTC_RELAY_PROBES
static void relay_entered(bool send)
{
    if (!atomic_load(&s_ready)) return;
    const TaskHandle_t self = xTaskGetCurrentTaskHandle();
    const uintptr_t here = (uintptr_t)__builtin_frame_address(0);
    xiaotai_critical_enter(&s_lock);
    unsigned role = ROLE_OTHER;
    uintptr_t top = 0;
    for (unsigned i = 0; i < THREAD_SLOTS; ++i) {
        if (s_slots[i].used && s_slots[i].task == self) {
            role = s_slots[i].role;
            top = s_slots[i].top;
            break;
        }
    }
    role_stats_t *stats = &s_stats[role];
    const uint32_t depth = top > here ? (uint32_t)(top - here) : 0U;
    uint32_t *count = send ? &stats->relay_sends : &stats->relay_finds;
    uint32_t *deepest = send ? &stats->relay_send_depth : &stats->relay_find_depth;
    if (*count != UINT32_MAX) ++*count;
    if (depth > *deepest) *deepest = depth;
    xiaotai_critical_exit(&s_lock);
}
#endif

#if XIAOTAI_TIRTC_RELAY_PROBES
/* Relay entries: what the package calls across its own objects. Arguments
 * pass through unchanged; only the types the linker sees matter. */
struct sockaddr;
int __real_turn_agent_send(void *stun, const struct sockaddr *relay, const struct sockaddr *peer, const void *data,
                           int bytes, const void *extern_info);
int __wrap_turn_agent_send(void *stun, const struct sockaddr *relay, const struct sockaddr *peer, const void *data,
                           int bytes, const void *extern_info);
void *__real_turn_agent_allocation_find_by_relay(void *stun, const struct sockaddr *relayed);
void *__wrap_turn_agent_allocation_find_by_relay(void *stun, const struct sockaddr *relayed);

int __wrap_turn_agent_send(void *stun, const struct sockaddr *relay, const struct sockaddr *peer, const void *data,
                           int bytes, const void *extern_info)
{
    relay_entered(true);
    return __real_turn_agent_send(stun, relay, peer, data, bytes, extern_info);
}

void *__wrap_turn_agent_allocation_find_by_relay(void *stun, const struct sockaddr *relayed)
{
    relay_entered(false);
    return __real_turn_agent_allocation_find_by_relay(stun, relayed);
}

#endif

void xt_memtrace_threads(void (*write)(void *ctx, const char *line), void *ctx)
{
    static const char *const roles[XT_RTC_THREAD_ROLES + 1U] = {"signal", "inbound", "outbound", "other"};
    if (!write || !atomic_load(&s_ready)) return;
    for (unsigned i = 0; i <= XT_RTC_THREAD_ROLES; ++i) {
        xiaotai_critical_enter(&s_lock);
        const role_stats_t s = s_stats[i];
        xiaotai_critical_exit(&s_lock);
        char line[200];
        char ended[12] = "-";
        if (s.ended_min_free != UINT32_MAX) snprintf(ended, sizeof(ended), "%" PRIu32, s.ended_min_free);
        snprintf(line, sizeof(line),
                 "+MEMTRACE-THREAD: role=%s created=%" PRIu32 " stack=%" PRIu32 " ended=%" PRIu32
                 " ended_min_free=%s untracked=%" PRIu32 " relay_sends=%" PRIu32 " relay_send_depth=%" PRIu32
                 " relay_finds=%" PRIu32 " relay_find_depth=%" PRIu32,
                 roles[i], s.created, s.stack, s.ended, ended, s.untracked, s.relay_sends, s.relay_send_depth,
                 s.relay_finds, s.relay_find_depth);
        write(ctx, line);
    }
}
#endif

int __wrap_freertos_ThreadCreateWithStackSize(void *handle, xt_thread_routine_t routine, void *arg, int stack_size,
                                              const char *name)
{
    if (name && !strcmp(name, "tg_taskq") && atomic_load(&s_starter) == xTaskGetCurrentTaskHandle()) {
        const uint32_t bytes = atomic_load(&s_queue_bytes);
        const bool compact = bytes && stack_size > 0 && bytes < (uint32_t)stack_size;
        if (bytes) stack_size = (int)bytes;
        /* Set before the queue's thread can run anything. */
        atomic_store(&s_queue_compact, compact);
        return __real_freertos_ThreadCreateWithStackSize(handle, routine, arg, stack_size, name);
    }
    if (!name || strcmp(name, "rtc_thread") != 0)
        return __real_freertos_ThreadCreateWithStackSize(handle, routine, arg, stack_size, name);
    const xt_rtc_thread_role_t role = new_thread_role();
    const uint32_t bytes = atomic_load(&s_bytes[role]);
    if (bytes) stack_size = (int)bytes;
#if XIAOTAI_TRANSPORT_MEMTRACE
    thread_slot_t *slot = claim(role, routine, arg);
    const int ok = __real_freertos_ThreadCreateWithStackSize(handle, slot ? trampoline : routine, slot ? slot : arg,
                                                             stack_size, s_names[role]);
    created(role, slot, ok, stack_size);
    return ok;
#else
    return __real_freertos_ThreadCreateWithStackSize(handle, routine, arg, stack_size, s_names[role]);
#endif
}
