// SPDX-License-Identifier: MIT
#pragma once
#include "freertos/FreeRTOS.h"

TaskHandle_t xTaskGetCurrentTaskHandle(void);
char *pcTaskGetName(TaskHandle_t task);
UBaseType_t uxTaskPriorityGet(TaskHandle_t task);
UBaseType_t uxTaskGetStackHighWaterMark(TaskHandle_t task);
void vTaskDelete(TaskHandle_t task);
BaseType_t xTaskCreatePinnedToCore(TaskFunction_t code, const char *name,
                                 uint32_t bytes, void *arg, UBaseType_t priority,
                                 TaskHandle_t *created, BaseType_t core);
