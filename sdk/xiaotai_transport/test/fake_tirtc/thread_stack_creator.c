// SPDX-License-Identifier: MIT
/* The package's platform layer as the role policy sees it: the linker sends
 * the test's calls to the wrapper and the wrapper's __real_ calls here. */
#include <stddef.h>

typedef void (*routine_t)(void *arg);
extern int fixture_thread_create(void *handle, routine_t routine, void *arg, int stack_size, const char *name);
int freertos_ThreadCreateWithStackSize(void *handle, routine_t routine, void *arg, int stack_size, const char *name);

int freertos_ThreadCreateWithStackSize(void *handle, routine_t routine, void *arg, int stack_size, const char *name)
{
    return fixture_thread_create(handle, routine, arg, stack_size, name);
}
