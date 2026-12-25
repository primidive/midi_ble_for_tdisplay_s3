#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "ble_midi.h"
#include "display.h"
#include "power.h"
#include "ui.h"

static const char *TAG = "power";

#define PIN_WAKE_A   GPIO_NUM_0
#define PIN_WAKE_B   GPIO_NUM_14
#define PIN_LCD_PWR  GPIO_NUM_15
#define PIN_LCD_BL   GPIO_NUM_38

static bool button_down(void)
{
    return gpio_get_level(PIN_WAKE_A) == 0 || gpio_get_level(PIN_WAKE_B) == 0;
}

void power_on_boot(void)
{
    /* Pins were held low during deep sleep: let the drivers use them again */
    gpio_deep_sleep_hold_dis();
    gpio_hold_dis(PIN_LCD_BL);
    gpio_hold_dis(PIN_LCD_PWR);
    if (esp_sleep_get_wakeup_causes() & (1UL << ESP_SLEEP_WAKEUP_EXT1)) {
        ESP_LOGI(TAG, "Woke from deep sleep (button)");
    }
}

void power_deep_sleep(void)
{
    ESP_LOGI(TAG, "Going to deep sleep");

    /* Silence anything still sounding (all notes off, every channel) */
    for (int ch = 0; ch < 16; ch++) {
        uint8_t m[3] = {(uint8_t)(0xB0 | ch), 123, 0};
        ble_midi_send(m, sizeof(m));
    }

    /* A button held while going to sleep would wake the board straight
     * away, so wait (up to 30 s) until both are released. */
    ui_show_message("Sleeping", "release button");
    for (int ms = 0; button_down() && ms < 30000; ms += 20) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    ui_show_message("Sleeping", "press button to wake");
    vTaskDelay(pdMS_TO_TICKS(1000));

    /* Screen off, and keep its power/backlight pins low while asleep */
    display_backlight(0);
    gpio_set_level(PIN_LCD_PWR, 0);
    gpio_hold_en(PIN_LCD_BL);
    gpio_hold_en(PIN_LCD_PWR);
    gpio_deep_sleep_hold_en();

    /* Wake when either button is pressed (both are active-low) */
    rtc_gpio_pullup_en(PIN_WAKE_A);
    rtc_gpio_pulldown_dis(PIN_WAKE_A);
    rtc_gpio_pullup_en(PIN_WAKE_B);
    rtc_gpio_pulldown_dis(PIN_WAKE_B);
    esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);  /* keep the pull-ups on */
    ESP_ERROR_CHECK(esp_sleep_enable_ext1_wakeup_io((1ULL << PIN_WAKE_A) | (1ULL << PIN_WAKE_B),
                                                    ESP_EXT1_WAKEUP_ANY_LOW));
    esp_deep_sleep_start();
}
