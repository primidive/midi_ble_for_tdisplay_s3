/*
 * Preset files on the web server:
 *   GET /presets                 - editor page
 *   GET /presets/slotNN.txt      - a slot file as text (NN = 01-32)
 *   PUT /presets/slotNN.txt      - replace a slot file (checked first;
 *                                  header X-OTA-Password required if set)
 */
#pragma once
#include "esp_http_server.h"

void web_presets_register(httpd_handle_t server);
