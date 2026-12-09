// SPDX-License-Identifier: MIT
#pragma once
/* The RTC stack's threads by role (tirtc_thread_stack.c). Linked where the
 * package starts its threads through its platform layer and no other policy
 * wraps that call; XIAOTAI_TIRTC_THREAD_ROLES says so. */
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    XT_RTC_THREAD_SIGNAL = 0, /* the listener's signaling */
    XT_RTC_THREAD_INBOUND,    /* the listener's thread shared by inbound links */
    XT_RTC_THREAD_OUTBOUND,   /* one link's own thread (outbound connects) */
    XT_RTC_THREAD_ROLES
} xt_rtc_thread_role_t;

/* On the task that calls TiRtcStart, right before it and right after it:
 * the threads created in between are the listener's, and the task queue
 * ("tg_taskq") TiRtcStart creates. The sizes hold for the threads of each
 * role created from this start on; 0 leaves the size the package asks for. */
void xt_tirtc_threads_start(uint32_t signal_bytes, uint32_t inbound_bytes, uint32_t outbound_bytes,
                            uint32_t queue_bytes);
void xt_tirtc_threads_started(void);

/* True while the last task queue started got less stack than the package
 * asked for: its token renewal then runs on a task of its own
 * (tirtc_refresh_stack.c). */
bool xt_tirtc_queue_compact(void);
