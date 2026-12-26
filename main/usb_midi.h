/*
 * USB MIDI output. Off by default: the USB port stays the normal USB serial
 * port (logs, automatic flashing). Holding GPIO14 while the board starts up
 * switches the port to USB MIDI until the next restart; MIDI then goes over
 * USB while a computer is connected, and over Bluetooth otherwise.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Called with true when a USB host has set the device up, false when unplugged */
typedef void (*usb_midi_status_cb_t)(bool mounted);

/* Take over the USB port as a MIDI device named `name` (logs stop) */
bool usb_midi_start(const char *name, usb_midi_status_cb_t on_status);
/* True when USB MIDI is on and a host is connected */
bool usb_midi_ready(void);
/* Send raw MIDI messages (status + data bytes) */
void usb_midi_send(const uint8_t *data, size_t len);
