/*
 * MIDI controller application: CardKB2 keys -> BLE MIDI, preset editing.
 *
 * Key layout (physical CardKB2 keys, modifiers ignored):
 *   Play buttons 1-16 :   1:Space  2:l   3:p   4:0
 *                         5:n      6:j   7:i   8:8
 *                         9:v     10:g  11:y  12:6
 *                        13:x     14:d  15:r  16:4
 *                         press = note on (whole chord), release = note off
 *                         (held while its values are edited: re-struck with the new sound)
 *   Fn / Sym          :  move selection up / down   (EDIT: value +1 / -1)
 *   w / 2             :  move selection left / right   (EDIT: left / right within
 *                        N1 ... VEL, stopping at either end)
 *   GPIO0             :  toggle NAVIGATE / EDIT (edits stay in RAM)
 *   GPIO14            :  panic - all notes off on all channels;
 *                         hold 5 s = save the slot's edits to flash
 *   q / 1             :  previous / next preset slot (1-32; with unsaved edits, asks first:
 *                        "Edits will be discarded" - w / 2 choose Cancel / Continue,
 *                        # (the a key) confirms)
 *                        (EDIT: notes -12 / +12, others -10 / +10)
 *   In table EDIT mode, q and w swap roles, and so do 1 and 2 (not on the sequencer
 *   screen or in performance mode).
 *   Del               :  switch view (TABLE <-> INFO)
 *   a                 :  notes as sharps (C#4) -> flats (Db4) -> numbers (61) (on release);
 *                         EDIT (also sequencer / performance): discard all unsaved edits
 *                         (asks first; performance-mode pitch / tempo alone: at once);
 *                         held 1 s: performance mode on / off (see below)
 *   Aa (caps)         :  sequencer play / stop (anywhere; follower: join / leave the leader)
 *   Enter             :  sequencer sync: off -> leader -> follower
 *
 * Sequencer screen: page 1 = 32 steps of 16th notes (2 bars) per button,
 * page 2 = M, G%, DR, VEL. Reached by moving right of VEL or left of N1;
 * moving past step 32 goes to page 2, and past either end back to the table.
 *   Fn / Sym          :  move up / down   (EDIT: step: up - + 0 1 ... 9 A ... F, down back to -; mode: down A -> H -> T -> O, up back;
 *                         gate % +5 / -5 (5-95); DR: B -> 21 ... 88 / back;
 *                         KIT: 1 -> 2 -> 9 ... 49 -> 57 / back; velocity +1 / -1)
 *   w / 2             :  move left / right (also in EDIT; past either end: back to the table;
 *                        held: keeps moving along the 32 steps, stopping at 1 / 32)
 *   q / 1             :  EDIT: BPM -1 / +1 (hold to repeat); otherwise nothing
 *   A buttons play their steps by themselves; H buttons only while held (and
 *   then not as a plain chord); a press on a T button switches its steps on /
 *   off (also not a chord; every T button starts off and stays as it is
 *   when the sequencer stops); an O button's steps never play and it plays
 *   its chord when pressed, like on the normal screen. The sequencer keeps
 *   running outside this mode.
 *
 * Performance mode (a held 1 s; again to leave): only the pitch and tempo can be edited.
 * The screen shows the pitch and a 4x4 grid of the buttons (1-4 bottom
 * row ... 13-16 top row) with the mode of each button that has steps.
 *   GPIO0             :  edit pitch / tempo on / off (PERF and the pitch frame turn red)
 *   Fn / Sym          :  editing: pitch +1 / -1 semitone
 *   w / 2             :  editing: BPM -1 / +1 (hold to repeat)
 *   q / 1             :  previous / next slot (also while the sequencer plays;
 *                        unsaved pitch / tempo changes alone are dropped without asking)
 *   Del               :  nothing
 *   The screen shows the header (slot, BPM, repeat n/4, battery) and the pitch
 *   (-48..+48), which moves every note of the slot in RAM, except buttons on
 *   channel 10. GPIO14 held 5 s saves the moved notes (and the pitch starts
 *   again from 0); leaving the mode or changing slot drops an unsaved pitch
 *   or tempo change. Buttons behave as on the sequencer screen (H plays its steps while
 *   held, T toggles; neither plays a plain chord), but no other sequencer setting
 *   can be changed. Playing, play / stop, sync and panic work as usual; Del does nothing.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "cardkb.h"
#include "presets.h"
#include "ble_midi.h"
#include "wifi.h"

/* Key IDs for the T-Display's own buttons (above the CardKB2 range) */
#define APP_KEY_GPIO0       100     /* board button GPIO0:  edit mode on/off */
#define APP_KEY_GPIO14      101     /* board button GPIO14: panic (all notes off) */
#define APP_KEY_GPIO14_HOLD 102     /* GPIO14 held for SAVE_HOLD_MS: write edits to flash */
#define SAVE_HOLD_MS        5000

/* Bluetooth pop-up: CONNECTING stays up while connecting; CONNECTED and
 * DISCONNECTED disappear by themselves after a couple of seconds */
/* How the note columns are shown (key a cycles through them) */
typedef enum { NOTE_FMT_NUMBER, NOTE_FMT_SHARP, NOTE_FMT_FLAT, NOTE_FMT_COUNT } note_fmt_t;

/* Pop-up messages (Bluetooth status, saving) */
typedef enum { BLE_MSG_NONE, BLE_MSG_CONNECTING, BLE_MSG_CONNECTED, BLE_MSG_DISCONNECTED,
               MSG_SAVED, MSG_SAVE_FAILED, MSG_NOTHING_TO_SAVE, MSG_DISCARDED,
               MSG_USB_MIDI, MSG_SYNC_OFF, MSG_SYNC_LEADER, MSG_SYNC_FOLLOWER,
               MSG_PERF_ON, MSG_PERF_OFF } ble_msg_t;

/* Sequencer sync between boards (S key) */
typedef enum { SYNC_OFF, SYNC_LEADER, SYNC_FOLLOWER, SYNC_MODE_COUNT } sync_mode_t;
#define BLE_MSG_SHOW_MS 2000

/* Wi-Fi setup screen: reached from INFO with GPIO0.
 *   Rows: Wi-Fi on / off (Enter switches; off = no network searching, the
 *   radio only for sync), network (Enter: scan and pick one, or type a
 *   hidden network's name), password, OTA password, Connect, Forget Wi-Fi.
 *   Fn / Sym = up / down, Enter = select, Del or GPIO0 = back to INFO.
 *   Typing: each key types its letter; Aa = caps lock; Sym held (or tapped
 *   before the key) = the symbol printed on the key; Del = erase;
 *   Enter = OK; GPIO0 = cancel. */
typedef enum { WSET_ROW_WIFI, WSET_ROW_NET, WSET_ROW_PASS, WSET_ROW_OTA, WSET_ROW_CONNECT, WSET_ROW_FORGET,
               WSET_ROWS } wset_row_t;
#define WSET_LIST_MAX 12
typedef struct {
    bool on;                     /* screen shown */
    int row;                     /* selected row */
    int typing;                  /* row being typed (-1 = none); WSET_ROW_NET = hidden name */
    char buf[65];                /* text being typed */
    bool caps, sym_held, sym_used, sym_once;
    bool list;                   /* network list shown */
    bool scanning;
    int list_sel, list_n;        /* list_sel == list_n: "type a name" */
    wifi_net_t nets[WSET_LIST_MAX];
    char ssid[33], pass[65], ota[65];
    bool ota_changed;            /* OTA password typed (saved on Connect) */
    bool confirm_forget;         /* Enter again to forget */
    bool joining;                /* after Connect: show "Joining" / "Connected" */
    char note[41];               /* result / hint line */
} wset_t;

/* TABLE: all 7 columns per button (notes 1-4, patch, channel, velocity) */
typedef enum { VIEW_TABLE, VIEW_INFO, VIEW_COUNT } view_t;

typedef struct {
    int slot;                    /* 0-31 */
    preset_t preset;             /* working copy of the current slot */
    bool dirty;                  /* unsaved edits */
    view_t view;
    int sel_row;                 /* selected button 0-15 */
    int sel_col[VIEW_COUNT];     /* selected column, per view */
    bool edit;                   /* EDIT (true) or NAVIGATE (false) mode */
    bool perf;                   /* performance mode (A held 1 s): no editing,
                                    GPIO0 then up / down change the pitch */
    int pitch;                   /* performance mode: semitones added to every note
                                    not on channel 10 (RAM only until saved) */
    bool confirm;                /* "Edits will be discarded" dialog shown */
    int confirm_sel;             /* ... its choice: 0 = Cancel, 1 = Continue */
    note_fmt_t note_fmt;         /* note columns: numbers, sharp names or flat names */
    uint16_t held;               /* bit per play button currently held */
    uint16_t seq_on;             /* bit per toggle (T) button switched on (not saved;
                                    cleared by a slot change and by panic; kept
                                    when the sequencer stops) */
    bool midi_connected;         /* host listening: MIDI is being sent */
    ble_midi_state_t ble;        /* waiting / connecting / connected */
    ble_msg_t ble_msg;           /* Bluetooth pop-up message being shown */
    bool seq_mode;               /* sequencer screen shown */
    int seq_col;                 /* sequencer cursor: 0-15 = steps, then mode, gate % */
    bool seq_playing;            /* sequencer running */
    int seq_beat;                /* beat being played (0-7), -1 when stopped */
    int seq_pass;                /* which of the 4 repeats of the 32 steps (0-3) */
    sync_mode_t sync_mode;       /* off / leader / follower */
    bool sync_leader;            /* follower: hearing a leader */
    bool sync_leader_playing;    /* follower: the leader's sequencer is running */
    bool sync_joined;            /* follower: plays along when the leader runs (caps) */
    int sync_bpm;                /* follower: the leader's tempo */
    bool usb_midi;               /* USB port switched to USB MIDI at start-up */
    bool usb_connected;          /* ... and a computer is connected: MIDI goes over USB */
    wset_t wset;                 /* Wi-Fi setup screen (INFO, then GPIO0) */
} app_state_t;

#define SEQ_COL_MODE NUM_STEPS        /* A/H/T/O mode column */
#define SEQ_COL_GATE (NUM_STEPS + 1)  /* gate % column */
#define SEQ_COL_DRUM (NUM_STEPS + 2)  /* B (button notes) or drum note 21-88 */
#define SEQ_COL_KIT  (NUM_STEPS + 3)  /* drum kit for DR notes */
#define SEQ_COL_VEL  (NUM_STEPS + 4)  /* velocity of the sequencer's notes */
#define SEQ_COLS     (NUM_STEPS + 5)

/* usb_midi: switch the USB port to USB MIDI (GPIO14 held at start-up) */
void app_start(bool usb_midi);

/* Start sequencer sync (after Wi-Fi has started) */
void app_sync_start(void);
/* Key callback (CardKB2 keys and the board buttons) */
void app_on_key(uint8_t key_id, cardkb_event_t event);
/* Read-only view of the state for drawing (call with ui_lock held) */
const app_state_t *app_state(void);
/* Number of editable columns in a view, and the preset parameter behind a column */
int app_view_cols(view_t view);
int app_col_param(view_t view, int col);
