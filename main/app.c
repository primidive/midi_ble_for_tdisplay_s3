#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "app.h"
#include "ble_midi.h"
#include "ui.h"
#include "user_config.h"

static const char *TAG = "app";

/* ---- Events from other tasks ---- */
typedef enum { EVT_KEY, EVT_MIDI_STATUS, EVT_MSG_TIMEOUT, EVT_SLOT_FILE } evt_type_t;
typedef struct {
    evt_type_t type;
    uint8_t key;
    cardkb_event_t key_event;
    ble_midi_state_t ble;
    int slot;                    /* EVT_SLOT_FILE: slot whose file changed */
    int64_t t_us;                /* when the event was received */
} app_evt_t;

static QueueHandle_t s_queue;
static app_state_t s;
static esp_timer_handle_t s_msg_timer;     /* hides the Bluetooth pop-up */

/* Play keys, in button order 1-16 */
static const uint8_t PLAY_KEYS[NUM_BUTTONS] = {
    CARDKB_KEY_SPACE, CARDKB_KEY_L, CARDKB_KEY_P, CARDKB_KEY_0,     /*  1- 4 */
    CARDKB_KEY_N,     CARDKB_KEY_J, CARDKB_KEY_I, CARDKB_KEY_8,     /*  5- 8 */
    CARDKB_KEY_V,     CARDKB_KEY_G, CARDKB_KEY_Y, CARDKB_KEY_6,     /*  9-12 */
    CARDKB_KEY_X,     CARDKB_KEY_D, CARDKB_KEY_R, CARDKB_KEY_4,     /* 13-16 */
};

/* ---- Outgoing MIDI, collected while handling an event and sent afterwards ---- */
static uint8_t s_out[512];
static size_t s_out_len;

static void out_msg(uint8_t status, uint8_t d1, uint8_t d2, size_t len)
{
    if (s_out_len + len > sizeof(s_out)) {
        ESP_LOGW(TAG, "MIDI buffer full");
        return;
    }
    s_out[s_out_len++] = status;
    s_out[s_out_len++] = d1 & 0x7F;
    if (len == 3) {
        s_out[s_out_len++] = d2 & 0x7F;
    }
}
#define OUT_CC(ch, cc, val)   out_msg(0xB0 | (ch), (cc), (val), 3)
#define OUT_PC(ch, prog)      out_msg(0xC0 | (ch), (prog), 0, 2)
#define OUT_NOTE(ch, n, vel)  out_msg(0x90 | (ch), (n), (vel), 3)

/* Buttons whose patch follows the one being edited: same channel and same
 * patch when the edit started. Fixed for the whole edit, so stepping past a
 * patch used by another button doesn't pull that button in too. */
static uint32_t s_patch_group;
static int s_patch_group_row = -1;          /* -1 = work it out at the next patch edit */

static uint8_t button_channel(int b)
{
    uint8_t ch = s.preset.v[P_CHANNEL][b];
    return (ch >= 1 && ch <= 16) ? ch - 1 : 0;
}

/* ---- Playing ---- */
static uint8_t s_sent_notes[NUM_BUTTONS][4];   /* notes sent at press, for the matching note-offs */
static uint8_t s_sent_count[NUM_BUTTONS];
static uint8_t s_sent_ch[NUM_BUTTONS];
/* How many held buttons are playing each note, per channel: a note shared
 * by several buttons is turned off only when the last of them is released */
static uint8_t s_note_users[16][128];

static void button_down(int b)
{
    if (s.held & (1u << b)) {
        return;
    }
    uint8_t ch = button_channel(b);
    uint8_t vel = s.preset.v[P_VOL][b];         /* VEL = this button's note velocity */
    int n = 0;
    for (int k = 0; k < 4; k++) {
        uint8_t note = s.preset.v[P_NOTE0 + k][b];
        if (note >= NOTE_MIN && note <= 127 && vel > 0) {   /* VEL 0 = silent */
            if (s_note_users[ch][note]) {
                OUT_NOTE(ch, note, 0);              /* already sounding: end it, then strike again */
            }
            OUT_NOTE(ch, note, vel > 127 ? 127 : vel);
            s_note_users[ch][note]++;
            s_sent_notes[b][n++] = note;
        }
    }
    s_sent_count[b] = n;
    s_sent_ch[b] = ch;
    s.held |= 1u << b;
}

static void button_up(int b)
{
    if (!(s.held & (1u << b))) {
        return;
    }
    for (int k = 0; k < s_sent_count[b]; k++) {
        uint8_t ch = s_sent_ch[b], note = s_sent_notes[b][k];
        if (s_note_users[ch][note] && --s_note_users[ch][note] == 0) {
            OUT_NOTE(ch, note, 0);                  /* note on, velocity 0 = note off */
        }
    }
    s.held &= ~(1u << b);
}

static void all_notes_off(void)
{
    for (int b = 0; b < NUM_BUTTONS; b++) {
        button_up(b);
    }
    for (int ch = 0; ch < 16; ch++) {
        OUT_CC(ch, 123, 0);                               /* All Notes Off */
    }
    memset(s_note_users, 0, sizeof(s_note_users));
}

/* ---- Sounds: bank select, program change, channel volume ---- */
static void out_button_sound(int b)
{
    uint8_t ch = button_channel(b), program, bank;
    if (presets_patch_lookup(s.preset.v[P_PATCH][b], &program, &bank)) {
        OUT_CC(ch, 0, bank);       /* Bank select MSB */
        OUT_CC(ch, 32, 0);         /* Bank select LSB */
        OUT_PC(ch, program);
    }
    OUT_CC(ch, 7, 127);            /* channel volume full: loudness comes from each button's velocity */
}

/* One program/volume per channel: like the original sketch, when several
 * buttons share a channel the last one's settings win. */
static void out_slot_sounds(void)
{
    int last[16];
    memset(last, -1, sizeof(last));
    for (int b = 0; b < NUM_BUTTONS; b++) {
        last[button_channel(b)] = b;
    }
    for (int ch = 0; ch < 16; ch++) {
        if (last[ch] >= 0) {
            out_button_sound(last[ch]);
        }
    }
}

/* ---- Slots ---- */
static void show_msg(ble_msg_t m)
{
    s.ble_msg = m;
    esp_timer_stop(s_msg_timer);
    esp_timer_start_once(s_msg_timer, BLE_MSG_SHOW_MS * 1000);
}

/* Edits live only in RAM until GPIO14 is held for 5 s */
static void save_to_flash(void)
{
    if (!s.dirty) {
        show_msg(MSG_NOTHING_TO_SAVE);
    } else if (presets_save(s.slot, &s.preset)) {
        s.dirty = false;
        show_msg(MSG_SAVED);
    } else {
        show_msg(MSG_SAVE_FAILED);
    }
}

/* Load s.slot from its file; show a problem with the file on the INFO view */
static void load_preset(void)
{
    char err[96];
    if (presets_load(s.slot, &s.preset, err, sizeof(err))) {
        ui_set_status("%s", "");
    } else {
        ui_set_status("%s", err);
    }
}

static void load_slot(int slot)
{
    bool discarded = s.dirty;               /* unsaved edits are dropped */
    s_patch_group_row = -1;
    all_notes_off();
    s.slot = slot;
    load_preset();
    presets_set_last_slot(slot);
    out_slot_sounds();
    s.dirty = false;
    if (discarded) {
        show_msg(MSG_DISCARDED);
    }
}

/* ---- Navigation / editing ---- */
int app_view_cols(view_t view)
{
    return view == VIEW_TABLE ? 7 : 0;
}

int app_col_param(view_t view, int col)
{
    static const int params[7] = {P_NOTE0, P_NOTE1, P_NOTE2, P_NOTE3, P_PATCH, P_CHANNEL, P_VOL};
    return params[col];
}

static void edit_value(int step)
{
    const int b = s.sel_row;
    const int p = app_col_param(s.view, s.sel_col[s.view]);
    int v = s.preset.v[p][b];

    switch (p) {
    case P_PATCH:
        v += step;
        v = v < PATCH_MIN ? PATCH_MIN : v > PATCH_MAX ? PATCH_MAX : v;
        break;
    case P_CHANNEL:
        v += step;
        v = v < 1 ? 1 : v > 16 ? 16 : v;
        break;
    case P_VOL:
        v += step;
        v = v < 0 ? 0 : v > 127 ? 127 : v;
        break;
    default:                                    /* notes */
        if (v < NOTE_MIN) {
            v = (step > 0) ? 60 : NOTE_NONE;    /* from "none", jump to middle C */
        } else {
            v += step;
            v = v < NOTE_MIN ? NOTE_NONE : v > NOTE_MAX ? NOTE_MAX : v;
        }
        break;
    }
    if (v == s.preset.v[p][b]) {
        return;
    }
    uint32_t changed = 1u << b;                 /* buttons whose sound this edit changes */
    if (p == P_PATCH) {
        if (s_patch_group_row != b) {
            s_patch_group = 0;
            for (int o = 0; o < NUM_BUTTONS; o++) {
                if (button_channel(o) == button_channel(b) &&
                    s.preset.v[P_PATCH][o] == s.preset.v[P_PATCH][b]) {
                    s_patch_group |= 1u << o;
                }
            }
            s_patch_group_row = b;
        }
        changed |= s_patch_group;
    }

    /* Buttons being held while their sound changes are re-struck with the
     * new sound: note-offs for the notes they were playing (sent from the
     * notes remembered at the press), then the new patch, then the new
     * notes at the new velocity. */
    const uint32_t restrike = s.held & changed;
    for (int o = 0; o < NUM_BUTTONS; o++) {
        if (restrike & (1u << o)) {
            button_up(o);
        }
    }

    for (int o = 0; o < NUM_BUTTONS; o++) {
        if (changed & (1u << o)) {
            s.preset.v[p][o] = (uint8_t)v;      /* patch: one patch per MIDI channel */
        }
    }
    s.dirty = true;
    if (p == P_PATCH) {
        out_button_sound(b);                    /* hear the new patch right away */
    }

    for (int o = 0; o < NUM_BUTTONS; o++) {
        if (restrike & (1u << o)) {
            button_down(o);
        }
    }
}

static void handle_key(uint8_t key, cardkb_event_t ev)
{
    for (int b = 0; b < NUM_BUTTONS; b++) {
        if (PLAY_KEYS[b] == key) {
            if (ev == CARDKB_PRESS) {
                button_down(b);
            } else if (ev == CARDKB_RELEASE) {
                button_up(b);
            }
            return;
        }
    }
    if (ev == CARDKB_RELEASE) {
        return;
    }

    const bool repeat = (ev == CARDKB_REPEAT);
    const int cols = app_view_cols(s.view);
    const bool notes_col = cols && app_col_param(s.view, s.sel_col[s.view]) <= P_NOTE3;
    int *col = &s.sel_col[s.view];

    switch (key) {
    case CARDKB_KEY_FN:                                 /* up */
    case CARDKB_KEY_SYM:                                /* down */
        if (!cols) break;
        if (s.edit) {
            int big = notes_col ? 12 : 10;
            edit_value(key == CARDKB_KEY_FN ? big : -big);
        } else {
            s.sel_row = (s.sel_row + (key == CARDKB_KEY_FN ? NUM_BUTTONS - 1 : 1)) % NUM_BUTTONS;
        }
        break;
    case CARDKB_KEY_W:                                  /* left */
    case CARDKB_KEY_2:                                  /* right */
        if (!cols) break;
        if (repeat && !s.edit) break;                   /* cursor: one column per press */
        if (s.edit) {
            edit_value(key == CARDKB_KEY_2 ? 1 : -1);
        } else {
            *col = (*col + (key == CARDKB_KEY_2 ? 1 : cols - 1)) % cols;
        }
        break;
    case APP_KEY_GPIO0:                                 /* edit mode on/off */
        if (repeat || !cols) break;
        s.edit = !s.edit;                       /* edits stay in RAM until saved */
        s_patch_group_row = -1;
        break;
    case CARDKB_KEY_H:
        if (repeat) break;
        s.edit = false;
        s.view = (s.view + 1) % VIEW_COUNT;
        break;
    case CARDKB_KEY_Q:                                  /* slot - */
    case CARDKB_KEY_1:                                  /* slot + */
        if (repeat || s.edit) break;                    /* no slot changes while editing */
        load_slot((s.slot + (key == CARDKB_KEY_1 ? 1 : NUM_SLOTS - 1)) % NUM_SLOTS);
        break;
    case CARDKB_KEY_A:                                  /* note names / numbers */
        if (!repeat) s.note_fmt = (s.note_fmt + 1) % NOTE_FMT_COUNT;   /* 60 -> C4 -> C4 (flats) */
        break;
    case APP_KEY_GPIO14:                                /* panic */
        if (!repeat) all_notes_off();
        break;
    case APP_KEY_GPIO14_HOLD:                           /* held 5 s: write edits to flash */
        save_to_flash();
        break;
    default:
        break;
    }
}

/* ---- Bluetooth status and pop-up ---- */
static void handle_ble_status(ble_midi_state_t st)
{
    ui_lock();
    ble_midi_state_t prev = s.ble;
    s.ble = st;
    s.midi_connected = (st == BLE_MIDI_CONNECTED);
    if (!s.midi_connected) {
        s.held = 0;
        memset(s_note_users, 0, sizeof(s_note_users));
    }
    esp_timer_stop(s_msg_timer);
    if (st == BLE_MIDI_CONNECTING) {
        s.ble_msg = BLE_MSG_CONNECTING;         /* stays until connected/dropped */
    } else {
        if (st == BLE_MIDI_CONNECTED) {
            s.ble_msg = BLE_MSG_CONNECTED;
        } else {
            s.ble_msg = (prev != BLE_MIDI_WAITING) ? BLE_MSG_DISCONNECTED : BLE_MSG_NONE;
        }
        if (s.ble_msg != BLE_MSG_NONE) {
            esp_timer_start_once(s_msg_timer, BLE_MSG_SHOW_MS * 1000);
        }
    }
    ui_unlock();
    ui_redraw();
}

/* ---- Task ---- */
static void app_task(void *arg)
{
    app_evt_t e;
    while (1) {
        xQueueReceive(s_queue, &e, portMAX_DELAY);
        s_out_len = 0;

        if (e.type == EVT_MIDI_STATUS) {
            handle_ble_status(e.ble);
            if (e.ble != BLE_MIDI_CONNECTED) {
                continue;
            }
            vTaskDelay(pdMS_TO_TICKS(500));     /* give the host a moment, then send patches */
        }

        static app_state_t before;
        ui_lock();
        before = s;
        if (e.type == EVT_KEY) {
            handle_key(e.key, e.key_event);
        } else if (e.type == EVT_SLOT_FILE) {
            s_patch_group_row = -1;
            if (e.slot == s.slot) {             /* current slot edited on the web page */
                all_notes_off();
                load_preset();
                s.dirty = false;
                out_slot_sounds();
            }
        } else if (e.type == EVT_MSG_TIMEOUT) {
            if (s.ble_msg != BLE_MSG_CONNECTING) {
                s.ble_msg = s.ble == BLE_MIDI_CONNECTING ? BLE_MSG_CONNECTING : BLE_MSG_NONE;
            }
        } else if (s.ble == BLE_MIDI_CONNECTED) {
            out_slot_sounds();                  /* still connected after the pause */
        }
        ui_unlock();

        /* Send MIDI before redrawing so the screen doesn't add latency */
        if (s_out_len) {
            ble_midi_send(s_out, s_out_len);
            if (e.type == EVT_KEY) {
                ESP_LOGI(TAG, "key %u %s -> MIDI sent %lld us after the key event",
                         e.key, e.key_event == CARDKB_PRESS ? "down" : "up",
                         esp_timer_get_time() - e.t_us);
            }
        }
        /* Only redraw if something on screen changed */
        if (e.type != EVT_KEY || memcmp(&before, &s, sizeof(s)) != 0) {
            ui_redraw();
        }
    }
}

static void on_midi_status(ble_midi_state_t st)
{
    app_evt_t e = {.type = EVT_MIDI_STATUS, .ble = st};
    xQueueSend(s_queue, &e, portMAX_DELAY);    /* status changes must not be lost */
}

static void on_slot_file_changed(int slot)
{
    app_evt_t e = {.type = EVT_SLOT_FILE, .slot = slot};
    xQueueSend(s_queue, &e, portMAX_DELAY);
}

static void on_msg_timer(void *arg)
{
    app_evt_t e = {.type = EVT_MSG_TIMEOUT};
    xQueueSend(s_queue, &e, 0);
}

void app_on_key(uint8_t key_id, cardkb_event_t event)
{
    /* Auto-repeat is only used by the left/right/up/down keys. Drop all other
     * repeats here so they never queue up in front of a key release. */
    if (event == CARDKB_REPEAT && key_id != CARDKB_KEY_W && key_id != CARDKB_KEY_2 &&
        key_id != CARDKB_KEY_FN && key_id != CARDKB_KEY_SYM) {
        return;
    }
    app_evt_t e = {.type = EVT_KEY, .key = key_id, .key_event = event, .t_us = esp_timer_get_time()};
    if (xQueueSend(s_queue, &e, 0) != pdTRUE) {
        ESP_LOGW(TAG, "Key event dropped");
    }
}

const app_state_t *app_state(void)
{
    return &s;
}

void app_start(void)
{
    s_queue = xQueueCreate(32, sizeof(app_evt_t));
    const esp_timer_create_args_t targs = {.callback = on_msg_timer, .name = "ble_msg"};
    ESP_ERROR_CHECK(esp_timer_create(&targs, &s_msg_timer));

    ui_lock();
    s.slot = presets_get_last_slot();
    load_preset();
    s.note_fmt = NOTE_FMT_SHARP;
    ui_unlock();
    ui_redraw();

    presets_set_changed_cb(on_slot_file_changed);
    xTaskCreate(app_task, "app", 4096, NULL, 7, NULL);
    ble_midi_init(USER_BLE_MIDI_NAME, on_midi_status);
}
