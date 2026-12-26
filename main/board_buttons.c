#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "app.h"
#include "board_buttons.h"

#define POLL_MS          10      /* = 1 FreeRTOS tick */
#define DEBOUNCE_POLLS   3       /* 30 ms stable */
#define REPEAT_DELAY_MS  400
#define REPEAT_RATE_MS   100

typedef struct {
    gpio_num_t pin;
    uint8_t key;
    bool pressed;        /* debounced state */
    int stable;          /* polls the raw state has differed from `pressed` */
    int held_ms;
    int next_repeat_ms;
    bool hold_sent;      /* long-hold action already sent for this press */
} button_t;

static button_t s_buttons[] = {
    {.pin = GPIO_NUM_0,  .key = APP_KEY_GPIO0},
    {.pin = GPIO_NUM_14, .key = APP_KEY_GPIO14},
};
static cardkb_event_cb_t s_on_event;

static void buttons_task(void *arg)
{
    while (1) {
        for (size_t i = 0; i < sizeof(s_buttons) / sizeof(s_buttons[0]); i++) {
            button_t *b = &s_buttons[i];
            bool raw = gpio_get_level(b->pin) == 0;          /* active low */
            if (raw != b->pressed) {
                if (++b->stable >= DEBOUNCE_POLLS) {
                    b->pressed = raw;
                    b->stable = 0;
                    b->held_ms = 0;
                    b->next_repeat_ms = REPEAT_DELAY_MS;
                    b->hold_sent = false;
                    s_on_event(b->key, raw ? CARDKB_PRESS : CARDKB_RELEASE);
                }
            } else {
                b->stable = 0;
                if (b->pressed) {
                    b->held_ms += POLL_MS;
                    if (b->pin == GPIO_NUM_14 && !b->hold_sent && b->held_ms >= SAVE_HOLD_MS) {
                        b->hold_sent = true;
                        s_on_event(APP_KEY_GPIO14_HOLD, CARDKB_PRESS);   /* save to flash */
                    }
                    if (b->held_ms >= b->next_repeat_ms) {
                        b->next_repeat_ms += REPEAT_RATE_MS;
                        s_on_event(b->key, CARDKB_REPEAT);
                    }
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(POLL_MS) ? pdMS_TO_TICKS(POLL_MS) : 1);
    }
}

void board_buttons_start(cardkb_event_cb_t on_event)
{
    s_on_event = on_event;
    gpio_config_t cfg = {
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pin_bit_mask = (1ULL << GPIO_NUM_0) | (1ULL << GPIO_NUM_14),
    };
    ESP_ERROR_CHECK(gpio_config(&cfg));
    /* A button already held (GPIO14 held to choose USB MIDI at start-up)
     * counts as pressed, so it does nothing until released and pressed again */
    for (size_t i = 0; i < sizeof(s_buttons) / sizeof(s_buttons[0]); i++) {
        s_buttons[i].pressed = gpio_get_level(s_buttons[i].pin) == 0;
        s_buttons[i].hold_sent = s_buttons[i].pressed;
    }
    xTaskCreate(buttons_task, "buttons", 2560, NULL, 6, NULL);
}
