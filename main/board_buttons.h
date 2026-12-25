/*
 * The T-Display-S3's two push buttons (GPIO0 = BOOT, GPIO14), reported like
 * keyboard keys: debounced press/release, plus auto-repeat while held.
 * Holding GPIO0 for 5 seconds puts the board into deep sleep (power.h).
 */
#pragma once
#include "cardkb.h"

/* Calls `on_event(key_id, event)` with APP_KEY_GPIO0 / APP_KEY_GPIO14 */
void board_buttons_start(cardkb_event_cb_t on_event);
