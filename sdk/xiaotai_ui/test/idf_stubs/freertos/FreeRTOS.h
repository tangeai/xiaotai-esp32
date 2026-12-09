#pragma once
typedef unsigned TickType_t;
typedef int BaseType_t;
#define pdFALSE 0
#define pdTRUE 1
#define pdMS_TO_TICKS(ms) (ms)
typedef struct { int nesting; } portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED {0}
#define portENTER_CRITICAL(mux) (++(mux)->nesting)
#define portEXIT_CRITICAL(mux) (--(mux)->nesting)
