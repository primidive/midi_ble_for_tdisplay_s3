/*
 * Bluetooth LE MIDI peripheral (Apple / MMA "MIDI over Bluetooth LE" spec).
 *   Service        03B80E5A-EDE8-4B33-A751-6CE34EC4C700
 *   Characteristic 7772E5DB-3868-4112-A1A9-F2669D106BF3 (read, write-no-rsp, notify)
 * The device advertises until a host (iPad, Mac, BLE-MIDI keyboard, ...)
 * connects and subscribes; MIDI messages are then sent as notifications.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Connection progress */
typedef enum {
    BLE_MIDI_WAITING,       /* advertising, no host */
    BLE_MIDI_CONNECTING,    /* host linked (pairing / setting up), not yet listening */
    BLE_MIDI_CONNECTED,     /* host subscribed - MIDI can be sent */
} ble_midi_state_t;

/* Called (from the Bluetooth task) whenever the state changes */
typedef void (*ble_midi_status_cb_t)(ble_midi_state_t state);

void ble_midi_init(const char *device_name, ble_midi_status_cb_t on_status);
bool ble_midi_connected(void);

/* Send one or more complete MIDI messages (status byte + data bytes each,
 * e.g. {0x90, 60, 127, 0x90, 64, 127}). Splits them into BLE packets as
 * needed. Messages are dropped if no host is connected. */
void ble_midi_send(const uint8_t *msgs, size_t len);
