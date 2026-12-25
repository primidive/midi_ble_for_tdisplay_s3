#pragma once
#include <stdbool.h>
#include "freertos/FreeRTOS.h"

/* Start Wi-Fi in station mode using the credentials from menuconfig.
 * Returns false if no SSID is configured. */
bool wifi_start(void);
/* Block until an IP address is obtained or the timeout expires. */
bool wifi_wait_connected(TickType_t timeout);
