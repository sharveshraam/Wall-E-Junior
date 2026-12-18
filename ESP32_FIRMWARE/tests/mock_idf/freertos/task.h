// Compile-only shim.
#pragma once
#include "freertos/FreeRTOS.h"
typedef void* TaskHandle_t;
void vTaskDelay(TickType_t ticks);
TickType_t xTaskGetTickCount(void);
BaseType_t xTaskCreatePinnedToCore(void (*fn)(void*), const char* name, uint32_t stack,
                                   void* arg, unsigned priority, TaskHandle_t* handle,
                                   int core);
BaseType_t xTaskCreate(void (*fn)(void*), const char* name, uint32_t stack, void* arg,
                       unsigned priority, TaskHandle_t* handle);
