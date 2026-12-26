/*
 * USB MIDI (optional, chosen at start-up by holding GPIO14).
 *
 * The ESP32-S3 has one USB port. Normally it's the built-in USB serial port
 * (logs, automatic flashing). usb_midi_start() hands it to TinyUSB as a
 * class-compliant USB MIDI device instead, until the next restart.
 */
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"
#include "usb_midi.h"

static const char *TAG = "usb_midi";

enum { ITF_NUM_MIDI = 0, ITF_NUM_MIDI_STREAMING, ITF_COUNT };
enum { EP_EMPTY = 0, EPNUM_MIDI };
#define CFG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_MIDI_DESC_LEN)

static const uint8_t s_cfg_desc[] = {
    /* config number, interface count, string index, total length, attributes, power (mA) */
    TUD_CONFIG_DESCRIPTOR(1, ITF_COUNT, 0, CFG_TOTAL_LEN, 0, 200),
    /* interface number, string index, EP out & in address, EP size */
    TUD_MIDI_DESCRIPTOR(ITF_NUM_MIDI, 4, EPNUM_MIDI, (0x80 | EPNUM_MIDI), 64),
};

static const char *s_str_desc[5] = {
    (char[]){0x09, 0x04},       /* 0: English */
    "LilyGO",                   /* 1: manufacturer */
    NULL,                       /* 2: product = the Bluetooth MIDI name (set at start) */
    "000001",                   /* 3: serial */
    NULL,                       /* 4: MIDI interface name */
};

static bool s_active;
static usb_midi_status_cb_t s_on_status;

static void on_usb_event(tinyusb_event_t *event, void *arg)
{
    if (event->id == TINYUSB_EVENT_ATTACHED || event->id == TINYUSB_EVENT_DETACHED) {
        if (s_on_status) {
            s_on_status(event->id == TINYUSB_EVENT_ATTACHED);
        }
    }
}

/* The MIDI interface always has an input too: read and discard whatever the
 * host sends so it never blocks */
static void usb_midi_rx_task(void *arg)
{
    uint8_t packet[4];
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(10));
        while (tud_midi_available()) {
            tud_midi_packet_read(packet);
        }
    }
}

bool usb_midi_start(const char *name, usb_midi_status_cb_t on_status)
{
    /* From here on the USB serial port is gone: silence logs so nothing
     * waits on a console no one can read */
    ESP_LOGI(TAG, "Switching the USB port to USB MIDI (logs off until restart)");
    esp_log_level_set("*", ESP_LOG_NONE);

    s_on_status = on_status;
    s_str_desc[2] = name;
    s_str_desc[4] = name;
    tinyusb_config_t cfg = TINYUSB_DEFAULT_CONFIG(on_usb_event);
    cfg.descriptor.string = s_str_desc;
    cfg.descriptor.string_count = sizeof(s_str_desc) / sizeof(s_str_desc[0]);
    cfg.descriptor.full_speed_config = s_cfg_desc;
    if (tinyusb_driver_install(&cfg) != ESP_OK) {
        return false;
    }
    xTaskCreate(usb_midi_rx_task, "usb_midi_rx", 2048, NULL, 5, NULL);
    s_active = true;
    return true;
}

bool usb_midi_ready(void)
{
    return s_active && tud_midi_mounted();
}

void usb_midi_send(const uint8_t *data, size_t len)
{
    if (usb_midi_ready()) {
        tud_midi_stream_write(0, data, len);
    }
}
