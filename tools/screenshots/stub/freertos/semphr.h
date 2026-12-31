#pragma once
#define xSemaphoreCreateRecursiveMutex() ((void *)1)
#define xSemaphoreTakeRecursive(s, t) (1)
#define xSemaphoreGiveRecursive(s) (1)
