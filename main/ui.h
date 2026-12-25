/*
 * Screen drawing (320x170 landscape).
 *   Header : slot number (* = unsaved), BLE MIDI indicator, view name, NAV/EDIT
 *   NOTES  : 8 buttons per page: button number + up to 4 chord notes
 *   SOUND  : 8 buttons per page: patch, channel, volume
 *   INFO   : firmware, Bluetooth, Wi-Fi/IP, keyboard status and key help
 * The page follows the selected button (buttons 1-8 / 9-16), like the original.
 */
#pragma once
#include <stdbool.h>

void ui_init(void);
/* Hold while changing app state that the screen shows */
void ui_lock(void);
void ui_unlock(void);
/* Ask the display task to redraw (returns immediately; requests are merged).
 * The screen is only ever redrawn after one of these requests. */
void ui_redraw(void);

/* Status lines shown on the INFO view (thread-safe, redraw automatically) */
void ui_set_info(const char *fmt, ...) __attribute__((format(printf, 1, 2)));      /* network */
void ui_set_status(const char *fmt, ...) __attribute__((format(printf, 1, 2)));    /* messages */
void ui_set_keyboard(const char *fmt, ...) __attribute__((format(printf, 1, 2)));  /* keyboard */
/* Battery: 0-100 % (-1 unknown); charging = estimate while on USB. Redraws only on change. */
void ui_set_battery(int percent, bool charging);
/* Message box in the middle of the screen (NULL line1 = hide). Redraws now. */
void ui_show_message(const char *line1, const char *line2);
/* OTA progress overlay 0-100 (shown on every view); -1 hides it */
void ui_set_progress(int percent);
