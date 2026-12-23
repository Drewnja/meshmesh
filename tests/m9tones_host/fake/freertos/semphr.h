#pragma once
#include <stdint.h>
typedef int* SemaphoreHandle_t;
constexpr uint32_t portMAX_DELAY=0xffffffff;
SemaphoreHandle_t xSemaphoreCreateMutex();
int xSemaphoreTake(SemaphoreHandle_t,uint32_t);
int xSemaphoreGive(SemaphoreHandle_t);
