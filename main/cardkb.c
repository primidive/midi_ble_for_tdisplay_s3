#include <stdbool.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "cardkb.h"
#include "ui.h"

static const char *TAG = "cardkb";

/* The two Grove data wires (menuconfig: CardKB2 pins). Default 43/44 = the
 * T-Display S3's own 4-pin connector; the console must then be on USB only. */
#define PIN_A           ((gpio_num_t)CONFIG_CARDKB_PIN_A)
#define PIN_B           ((gpio_num_t)CONFIG_CARDKB_PIN_B)
#define CARDKB_BAUD     115200
#define POLL_MS         10    /* must be >= 1 FreeRTOS tick (10 ms at 100 Hz) */

#define PKT_HEADER      0xAA
#define PKT_LEN_ID      0x03
#define STATE_PRESSED   0x01
#define STATE_RELEASED  0x02

static cardkb_event_cb_t s_on_event;
static uint64_t s_pressed;          /* bit per key currently held */

/* One packet parser per input pin */
typedef struct {
    uart_port_t port;
    gpio_num_t pin;
    uint8_t buf[5];
    int len;
} rx_t;

static rx_t s_rx[2] = {
    {.port = UART_NUM_1, .pin = PIN_B},
    {.port = UART_NUM_2, .pin = PIN_A},
};
static int s_active = -1;   /* index of the pin the keyboard was found on */

static void handle_event(uint8_t kidx, uint8_t state)
{
    if (kidx >= CARDKB_NUM_KEYS) {
        return;
    }
    const uint64_t bit = 1ULL << kidx;
    cardkb_event_t ev;
    if (state == STATE_PRESSED) {
        ev = (s_pressed & bit) ? CARDKB_REPEAT : CARDKB_PRESS;
        s_pressed |= bit;
    } else {
        if (!(s_pressed & bit)) {
            return;     /* release without a press we saw - ignore */
        }
        s_pressed &= ~bit;
        ev = CARDKB_RELEASE;
    }
    if (ev != CARDKB_REPEAT) {
        ESP_LOGD(TAG, "Key %u %s", kidx, ev == CARDKB_PRESS ? "pressed" : "released");
    }
    s_on_event(kidx, ev);
}

static void parse_byte(int idx, uint8_t b)
{
    rx_t *rx = &s_rx[idx];
    if (rx->len == 0 && b != PKT_HEADER) {
        return;                           /* wait for a header byte */
    }
    rx->buf[rx->len++] = b;
    if (rx->len < 5) {
        return;
    }
    rx->len = 0;

    const uint8_t *p = rx->buf;
    bool ok = p[1] == PKT_LEN_ID &&
              (p[3] == STATE_PRESSED || p[3] == STATE_RELEASED) &&
              p[4] == (uint8_t)(p[1] + p[2] + p[3]);
    if (!ok) {
        return;
    }
    if (s_active != idx) {
        ESP_LOGI(TAG, "CardKB2 found on GPIO%d", rx->pin);
        ui_set_keyboard("CardKB2 on GPIO%d", rx->pin);
        s_active = idx;
    }
    handle_event(p[2], p[3]);
}

static void cardkb_task(void *arg)
{
    uint8_t buf[64];
    while (1) {
        if (s_active < 0) {
            /* Keyboard pin not known yet: poll both inputs */
            for (int i = 0; i < 2; i++) {
                int n = uart_read_bytes(s_rx[i].port, buf, sizeof(buf), 0);
                for (int j = 0; j < n; j++) {
                    parse_byte(i, buf[j]);
                }
            }
            vTaskDelay(pdMS_TO_TICKS(POLL_MS) ? pdMS_TO_TICKS(POLL_MS) : 1);
        } else {
            /* Block until a full 5-byte packet arrives, so key events are
             * handled within ~1 ms instead of waiting for the next poll. */
            int n = uart_read_bytes(s_rx[s_active].port, buf, 5, pdMS_TO_TICKS(100));
            for (int j = 0; j < n; j++) {
                parse_byte(s_active, buf[j]);
            }
        }
    }
}

void cardkb_start(cardkb_event_cb_t on_event)
{
    s_on_event = on_event;

    const uart_config_t cfg = {
        .baud_rate = CARDKB_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    for (int i = 0; i < 2; i++) {
        /* Plain input first: GPIO43 starts up as the UART0 TX output */
        gpio_reset_pin(s_rx[i].pin);
        gpio_set_direction(s_rx[i].pin, GPIO_MODE_INPUT);
        ESP_ERROR_CHECK(uart_driver_install(s_rx[i].port, 256, 0, 0, NULL, 0));
        ESP_ERROR_CHECK(uart_param_config(s_rx[i].port, &cfg));
        /* Receive only: no TX pin, so the T-Display never drives either wire */
        ESP_ERROR_CHECK(uart_set_pin(s_rx[i].port, UART_PIN_NO_CHANGE, s_rx[i].pin,
                                     UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
        gpio_pullup_en(s_rx[i].pin);   /* keep the line idle-high if unplugged */
    }

    ui_set_keyboard("waiting for a key press");
    xTaskCreate(cardkb_task, "cardkb", 3072, NULL, 6, NULL);
}
