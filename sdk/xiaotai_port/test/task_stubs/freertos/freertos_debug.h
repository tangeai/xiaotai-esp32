// SPDX-License-Identifier: MIT
#pragma once
/* What diag.c walks the task lists with when FreeRTOS keeps no trace
 * facility: ESP-IDF's task iterator and snapshot, and the stack queries. */
#include <stdint.h>
#include "freertos/task.h"

typedef uint8_t StackType_t;
typedef int BaseType_t;
#define pdTRUE 1
#define pdFALSE 0

typedef struct {
    UBaseType_t uxCurrentListIndex;
    void *pxNextListItem;
    TaskHandle_t pxTaskHandle;
} TaskIterator_t;

typedef struct {
    void *pxTCB;
    StackType_t *pxTopOfStack;
    StackType_t *pxEndOfStack;
} TaskSnapshot_t;

void vTaskSuspendAll(void);
BaseType_t xTaskResumeAll(void);
int xTaskGetNext(TaskIterator_t *iterator);
BaseType_t vTaskGetSnapshot(TaskHandle_t task, TaskSnapshot_t *snapshot);
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t task);
StackType_t *xTaskGetStackStart(TaskHandle_t task);
