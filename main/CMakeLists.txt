idf_component_register(SRCS "main.c" "app.c" "presets.c" "ble_midi.c" "ui.c"
                            "display.c" "cardkb.c" "board_buttons.c" "battery.c" "wifi.c" "ota_server.c" "web_presets.c" "usb_midi.c" "sync.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_lcd esp_driver_gpio esp_driver_uart esp_adc esp_wifi esp_netif
                                esp_event esp_timer nvs_flash fatfs esp_http_server app_update bt)

# Wi-Fi details are set in user_config.h (or the git-ignored user_secrets.h).
