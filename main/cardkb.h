/*
 * M5Stack CardKB2 keyboard in UART mode (select on the keyboard with Fn+Sym+2).
 *
 * Protocol (from M5Stack's M5Unit-KEYBOARD driver, unit_CardKB2UART.cpp):
 *   115200 8N1, keyboard -> host only. One 5-byte packet per key event:
 *     0xAA, 0x03, key_id, key_state, checksum
 *   key_id    : 0-42 = row * 11 + column (see CARDKB_KEY_* below)
 *   key_state : 0x01 pressed (re-sent every 50 ms while held), 0x02 released
 *   checksum  : (0x03 + key_id + key_state) & 0xFF
 *
 * The Grove cable is wired to GPIO17 and GPIO18. Since we only ever receive,
 * both pins are configured as UART inputs and whichever one carries the
 * keyboard's TX line is used - so the yellow/white wires can go either way.
 */
#pragma once
#include <stdint.h>

/* Physical key IDs (row * 11 + column) */
enum {
    /* row 1 */
    CARDKB_KEY_1 = 0, CARDKB_KEY_2, CARDKB_KEY_3, CARDKB_KEY_4, CARDKB_KEY_5,
    CARDKB_KEY_6, CARDKB_KEY_7, CARDKB_KEY_8, CARDKB_KEY_9, CARDKB_KEY_0,
    /* row 2 (10 = no key) */
    CARDKB_KEY_Q = 11, CARDKB_KEY_W, CARDKB_KEY_E, CARDKB_KEY_R, CARDKB_KEY_T,
    CARDKB_KEY_Y, CARDKB_KEY_U, CARDKB_KEY_I, CARDKB_KEY_O, CARDKB_KEY_P, CARDKB_KEY_DEL,
    /* row 3 */
    CARDKB_KEY_AA = 22, CARDKB_KEY_A, CARDKB_KEY_S, CARDKB_KEY_D, CARDKB_KEY_F,
    CARDKB_KEY_G, CARDKB_KEY_H, CARDKB_KEY_J, CARDKB_KEY_K, CARDKB_KEY_L, CARDKB_KEY_ENTER,
    /* row 4 */
    CARDKB_KEY_FN = 33, CARDKB_KEY_SYM, CARDKB_KEY_Z, CARDKB_KEY_X, CARDKB_KEY_C,
    CARDKB_KEY_V, CARDKB_KEY_B, CARDKB_KEY_N, CARDKB_KEY_M, CARDKB_KEY_SPACE,
    CARDKB_NUM_KEYS
};

typedef enum {
    CARDKB_PRESS,     /* key went down */
    CARDKB_REPEAT,    /* key still held (keyboard auto-repeat, every 50 ms after 300 ms) */
    CARDKB_RELEASE,   /* key went up */
} cardkb_event_t;

typedef void (*cardkb_event_cb_t)(uint8_t key_id, cardkb_event_t event);

/* Start a background task that reads the keyboard and reports key events.
 * The callback runs in the keyboard task. */
void cardkb_start(cardkb_event_cb_t on_event);
