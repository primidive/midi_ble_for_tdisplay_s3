/*
 * BLE MIDI controller for the LilyGO T-Display-S3 + M5Stack CardKB2 (UART mode).
 * Port of the Arduino "midi_client" sketch (T-Display S2, keypad + rotary encoder).
 *
 *   - 16 play buttons on the CardKB2 send MIDI note on/off (up to 4-note chords)
 *     over Bluetooth LE MIDI, each on its own channel/patch/volume.
 *   - 32 preset slots from midi_init.h; edits are saved to flash.
 *   - The rotary encoder is replaced by CardKB2 keys plus the board's GPIO0 /
 *     GPIO14 buttons for up/down (see app.h for the layout).
 *   - Wi-Fi OTA updates: http://<ip>/ or ./ota.sh <ip> (IP on the INFO view).
 *
 * Rollback: after an OTA update the new firmware must connect to Wi-Fi within
 * WIFI_CONFIRM_TIMEOUT_MS, otherwise the device reboots into the previous firmware.
 */
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "esp_ota_ops.h"
#include "nvs_flash.h"
#include "app.h"
#include "board_buttons.h"
#include "battery.h"
#include "cardkb.h"
#include "ota_server.h"
#include "presets.h"
#include "ui.h"
#include "wifi.h"

static const char *TAG = "main";

#define WIFI_CONFIRM_TIMEOUT_MS 30000

static void init_nvs(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
}

static void on_wifi_started(void)
{
    ota_server_start();
    app_sync_start();            /* sequencer sync with other boards (ESP-NOW) */
}

void app_main(void)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    bool pending_verify = esp_ota_get_state_partition(running, &state) == ESP_OK &&
                          state == ESP_OTA_IMG_PENDING_VERIFY;
    ESP_LOGI(TAG, "Firmware v%s running from '%s'%s", esp_app_get_description()->version,
             running->label, pending_verify ? " (new, pending verification)" : "");

    /* Older firmware held the display power/backlight pins low in deep
     * sleep; make sure they're released */
    gpio_deep_sleep_hold_dis();
    gpio_hold_dis(GPIO_NUM_15);
    gpio_hold_dis(GPIO_NUM_38);

    /* GPIO14 held while starting up: use the USB port for MIDI (until the
     * next restart) instead of the USB serial port */
    gpio_config_t btn = {.mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE,
                         .pin_bit_mask = 1ULL << GPIO_NUM_14};
    gpio_config(&btn);
    vTaskDelay(pdMS_TO_TICKS(20));
    const bool usb_midi = gpio_get_level(GPIO_NUM_14) == 0;

    init_nvs();
    ui_init();
    presets_init();
    app_start(usb_midi);         /* also starts Bluetooth MIDI (and USB MIDI if chosen) */
    cardkb_start(app_on_key);
    board_buttons_start(app_on_key);   /* GPIO0 = edit, GPIO14 = panic / hold to save */
    battery_start();

    /* Wi-Fi from the setup screen (INFO, then GPIO0) or user_secrets.h; the
     * web server and ESP-NOW sync start with the radio, also if that is later */
    if (!wifi_start(on_wifi_started)) {
        if (app_state()->sync_mode != SYNC_OFF) {
            wifi_radio_on();     /* sync was on: radio for ESP-NOW only */
        }
    }

    bool connected = wifi_wait_connected(pdMS_TO_TICKS(WIFI_CONFIRM_TIMEOUT_MS));
    if (pending_verify) {
        if (connected) {
            ESP_LOGI(TAG, "New firmware confirmed");
            esp_ota_mark_app_valid_cancel_rollback();
            ui_set_status("Updated to v%s", esp_app_get_description()->version);
        } else {
            ESP_LOGE(TAG, "New firmware could not connect - rolling back");
            ui_set_status("No Wi-Fi: rolling back");
            vTaskDelay(pdMS_TO_TICKS(2000));
            esp_ota_mark_app_invalid_rollback_and_reboot();
        }
    }
}
