idf_component_register(SRCS "main.c" "app.c" "presets.c" "ble_midi.c" "ui.c"
                            "display.c" "cardkb.c" "board_buttons.c" "battery.c" "wifi.c" "ota_server.c" "web_presets.c" "usb_midi.c" "sync.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_lcd esp_driver_gpio esp_driver_uart esp_adc esp_wifi esp_netif
                                esp_event esp_timer nvs_flash fatfs esp_http_server app_update bt)

# Wi-Fi details come from environment variables, so they are never stored in
# the project (or git):   export WIFI_SSID='...'   export WIFI_PASSWORD='...'
# They are read when the build is configured: after changing them run
# `idf.py reconfigure` (./ota.sh does this automatically).
foreach(var WIFI_SSID WIFI_PASSWORD)
    set(val "$ENV{${var}}")
    if(var STREQUAL "WIFI_SSID" AND val STREQUAL "")
        message(WARNING "WIFI_SSID environment variable is not set - this firmware will have no Wi-Fi (and no OTA updates).")
    endif()
    string(REPLACE "\\" "\\\\" val "${val}")        # escape for a C string
    string(REPLACE "\"" "\\\"" val "${val}")
    string(REPLACE ";" "$<SEMICOLON>" val "${val}")  # keep ; from splitting the value
    target_compile_definitions(${COMPONENT_LIB} PRIVATE "USER_${var}=\"${val}\"")
endforeach()
