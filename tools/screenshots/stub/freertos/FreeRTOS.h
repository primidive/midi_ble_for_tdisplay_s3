#pragma once
#include <stdint.h>
typedef void *SemaphoreHandle_t; typedef void *TaskHandle_t; typedef int BaseType_t; typedef uint32_t TickType_t;
#define portMAX_DELAY 0xffffffff
#define pdTRUE 1
#define pdFALSE 0
#define pdMS_TO_TICKS(x) (x)
