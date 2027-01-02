#pragma once
#include <stdbool.h>
#include "esp_http_server.h"

/* Start the HTTP server:
 *   GET  /        - upload page
 *   POST /update  - raw firmware .bin in the request body
 *                   (header X-OTA-Password required if an OTA password is
 *                   set: on the Wi-Fi setup screen, or in menuconfig) */
void ota_server_start(void);

/* True if the request carries the right X-OTA-Password header (or none is set) */
bool ota_server_password_ok(httpd_req_t *req);
