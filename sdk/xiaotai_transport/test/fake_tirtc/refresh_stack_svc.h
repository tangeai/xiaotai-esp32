// SPDX-License-Identifier: MIT
#pragma once
#include <stdbool.h>

typedef struct {
    unsigned calls;
    bool on_borrowed;
    void *args[4];
    int out_size, result;
} refresh_seen_t;

extern refresh_seen_t refresh_seen;
bool refresh_on_borrowed_now(void);
int svc_refresh_signal_token(void *config, void *token, void *out, int out_size, void *expires);
