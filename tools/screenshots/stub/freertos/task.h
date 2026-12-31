#pragma once
#define xTaskNotifyGive(t) ((void)0)
#define ulTaskNotifyTake(a, b) (1)
#define xTaskCreatePinnedToCore(...) (1)
#define xTaskCreate(...) (1)
#define vTaskDelay(x) ((void)0)
