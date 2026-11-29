// SPDX-License-Identifier: MIT
/* The package's refresh, defined apart so that the test's call to it is an
 * undefined reference that --wrap sends to the wrapper. */
#include <stdbool.h>

#include "refresh_stack_svc.h"

refresh_seen_t refresh_seen;

int svc_refresh_signal_token(void *config, void *token, void *out, int out_size, void *expires)
{
    ++refresh_seen.calls;
    refresh_seen.on_borrowed = refresh_on_borrowed_now();
    refresh_seen.args[0] = config;
    refresh_seen.args[1] = token;
    refresh_seen.args[2] = out;
    refresh_seen.args[3] = expires;
    refresh_seen.out_size = out_size;
    return refresh_seen.result;
}
