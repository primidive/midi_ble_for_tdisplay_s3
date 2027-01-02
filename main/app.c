#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "app.h"
#include "ble_midi.h"
#include "usb_midi.h"
#include "sync.h"
#include "ui.h"
#include "user_config.h"

static const char *TAG = "app";

/* ---- Events from other tasks ---- */
typedef enum { EVT_KEY, EVT_MIDI_STATUS, EVT_MSG_TIMEOUT, EVT_SLOT_FILE,
               EVT_SEQ_TICK, EVT_SEQ_GATE, EVT_USB_STATUS, EVT_SYNC_RX, EVT_SYNC_HB,
               EVT_A_HOLD, EVT_WIFI_SCAN } evt_type_t;
typedef struct {
    evt_type_t type;
    uint8_t key;
    cardkb_event_t key_event;
    ble_midi_state_t ble;
    int slot;                    /* EVT_SLOT_FILE: slot whose file changed */
    bool usb;                    /* EVT_USB_STATUS: computer connected */
    int64_t t_us;                /* when the event was received */
    sync_pkt_t sync;             /* EVT_SYNC_RX: the leader's packet (t_us = arrival) */
} app_evt_t;

static QueueHandle_t s_queue;
static app_state_t s;
static esp_timer_handle_t s_msg_timer;     /* hides the Bluetooth pop-up */
static esp_timer_handle_t s_a_timer;       /* A key held long enough: performance mode */
static esp_timer_handle_t s_seq_timer;     /* sequencer: one tick per step */
static esp_timer_handle_t s_gate_timer;    /* sequencer: next early note-off (gate < 100 %) */
static esp_timer_handle_t s_sync_timer;    /* sync heartbeat / leader timeout check */

/* Step timing: the timer is one-shot and re-armed for an absolute time, so
 * a follower can nudge the next step to stay locked to its leader. */
static portMUX_TYPE s_tick_mux = portMUX_INITIALIZER_UNLOCKED;
static int64_t s_tick_at;                  /* when the current step started */
static int64_t s_next_at;                  /* when the next step starts */
static int64_t s_period_us;                /* step length */
static int64_t s_sync_last_rx;             /* follower: last packet from the leader */
static int64_t s_sync_err_min;             /* follower: smallest timing error this round */
static int s_sync_err_n;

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
/* The notes a button is sounding, remembered for the matching note-offs.
 * Each button has one voice for live playing and one for the sequencer. */
typedef struct {
    uint8_t notes[4];
    uint8_t count;
    uint8_t ch;
    bool on;
} voice_t;
static voice_t s_live[NUM_BUTTONS], s_seqv[NUM_BUTTONS];
/* How many voices are playing each note, per channel: a note shared by
 * several buttons is turned off only when the last of them stops */
static uint8_t s_note_users[16][128];
static int s_seq_step = -1;                /* step being played, -1 = stopped */
static int64_t s_off_at[NUM_BUTTONS];      /* when each step's notes end (0 = at the next step) */

/* Start the button's chord (its notes and channel) on a voice, at `vel` */
/* Channel 10 plays one drum kit at a time, but sequencer DR notes choose a
 * kit per button (KIT) and buttons on channel 10 have their own PAT. Before
 * each note on channel 10 the kit it needs is selected if the channel isn't
 * on it already; sounding notes keep their kit (on most synths). */
static int s_ch10_patch = -1;                       /* patch last sent to channel 10; -1 = unknown */
static void ch10_select(int patch)
{
    uint8_t program, bank;
    if (patch != s_ch10_patch && presets_patch_lookup(patch, &program, &bank)) {
        OUT_CC(DRUM_CHANNEL, 0, bank);
        OUT_CC(DRUM_CHANNEL, 32, 0);
        OUT_PC(DRUM_CHANNEL, program);
        s_ch10_patch = patch;
    }
}

static void voice_on_vel(voice_t *v, int b, uint8_t vel)
{
    uint8_t ch = button_channel(b);
    if (ch == DRUM_CHANNEL && vel > 0) {
        ch10_select(s.preset.v[P_PATCH][b]);        /* the button's own kit */
    }
    int n = 0;
    for (int k = 0; k < 4; k++) {
        uint8_t note = s.preset.v[P_NOTE0 + k][b];
        if (note >= NOTE_MIN && note <= 127 && vel > 0) {   /* VEL 0 = silent */
            if (s_note_users[ch][note]) {
                OUT_NOTE(ch, note, 0);              /* already sounding: end it, then strike again */
            }
            OUT_NOTE(ch, note, vel > 127 ? 127 : vel);
            s_note_users[ch][note]++;
            v->notes[n++] = note;
        }
    }
    v->count = n;
    v->ch = ch;
    v->on = true;
}

/* Live playing: the button's own velocity (VEL) */
static void voice_on(voice_t *v, int b)
{
    voice_on_vel(v, b, s.preset.v[P_VOL][b]);
}

/* Start a single drum note on channel 10 (sequencer steps with a DR note),
 * from drum kit `kit` */
static void voice_on_drum(voice_t *v, uint8_t note, uint8_t vel, uint8_t kit)
{
    v->count = 0;
    v->ch = DRUM_CHANNEL;
    if (vel > 0) {
        ch10_select(kit);
        if (s_note_users[DRUM_CHANNEL][note]) {
            OUT_NOTE(DRUM_CHANNEL, note, 0);
        }
        OUT_NOTE(DRUM_CHANNEL, note, vel > 127 ? 127 : vel);
        s_note_users[DRUM_CHANNEL][note]++;
        v->notes[v->count++] = note;
    }
    v->on = true;
}

static void voice_off(voice_t *v)
{
    if (!v->on) {
        return;
    }
    for (int k = 0; k < v->count; k++) {
        uint8_t ch = v->ch, note = v->notes[k];
        if (s_note_users[ch][note] && --s_note_users[ch][note] == 0) {
            OUT_NOTE(ch, note, 0);                  /* note on, velocity 0 = note off */
        }
    }
    v->on = false;
}

static bool seq_has_steps(int b)
{
    for (int i = 0; i < NUM_STEPS; i++) {
        if (s.preset.seq[b][i] & SEQ_PASS_MASK) {
            return true;
        }
    }
    return false;
}

static bool seq_auto(int b)
{
    return s.preset.seq_auto & (1u << b);
}

/* Sequencer-screen behaviour (H buttons play while held, T buttons toggle,
 * neither plays a plain chord): on the sequencer screen and in performance mode */
static bool seq_screen(void)
{
    return s.seq_mode || s.perf;
}

static bool seq_toggle(int b)
{
    return s.preset.seq_toggle & (1u << b);
}

/* Off (O): the row never plays; the button plays its chord on every screen */
static bool seq_off(int b)
{
    return s.preset.seq_off & (1u << b);
}

/* Hold mode (H): none of A, T, O */
static bool seq_hold(int b)
{
    return !seq_auto(b) && !seq_toggle(b) && !seq_off(b);
}

/* Does button b's sequencer row play right now (if its step is on)? */
static bool seq_row_plays(int b)
{
    uint16_t bit = 1u << b;
    if (seq_off(b)) return false;
    if (seq_auto(b)) return true;
    if (seq_toggle(b)) return s.seq_on & bit;
    return seq_screen() && (s.held & bit);
}

/* Stop the note button b's sequencer row is sounding now */
static void seq_row_silence(int b)
{
    voice_off(&s_seqv[b]);
    s_off_at[b] = 0;
}

/* Button b's mode, one step along A -> H -> T -> O (dir +1, Sym / down) or
 * back (dir -1, Fn / up); stops at either end. Returns true if it changed. */
static bool seq_change_mode(int b, int dir)
{
    uint16_t bit = 1u << b;
    int m = seq_auto(b) ? 0 : seq_toggle(b) ? 2 : seq_off(b) ? 3 : 1;
    int nm = m + dir;
    nm = nm < 0 ? 0 : nm > 3 ? 3 : nm;
    if (nm == m) {
        return false;
    }
    s.preset.seq_auto = nm == 0 ? (s.preset.seq_auto | bit) : (s.preset.seq_auto & ~bit);
    s.preset.seq_toggle = nm == 2 ? (s.preset.seq_toggle | bit) : (s.preset.seq_toggle & ~bit);
    s.preset.seq_off = nm == 3 ? (s.preset.seq_off | bit) : (s.preset.seq_off & ~bit);
    s.seq_on &= ~bit;                           /* a new T button starts off */
    s.dirty = true;
    if (!seq_row_plays(b)) {
        seq_row_silence(b);                     /* now H and not held, T and off, or O */
    }
    return true;
}

/* On the sequencer screen, a hold (H) or toggle (T) button with steps
 * doesn't play its chord directly: holding an H button lets its steps sound
 * while the sequencer runs; pressing a T button switches its steps on / off.
 * The same in performance mode. On the normal (NAV/EDIT) screen every
 * button always plays its chord, and so does an off (O) button everywhere. */
static bool seq_gated(int b)
{
    return seq_screen() && !seq_auto(b) && !seq_off(b) && seq_has_steps(b);
}

static void button_down(int b)
{
    if (s.held & (1u << b)) {
        return;
    }
    s.held |= 1u << b;
    if (!seq_gated(b)) {
        voice_on(&s_live[b], b);
    } else if (seq_toggle(b)) {
        s.seq_on ^= 1u << b;                    /* T button: steps on / off */
        if (!(s.seq_on & (1u << b))) {
            seq_row_silence(b);
        }
    }
}

static void button_up(int b)
{
    if (!(s.held & (1u << b))) {
        return;
    }
    s.held &= ~(1u << b);
    voice_off(&s_live[b]);
    if (seq_hold(b)) {
        voice_off(&s_seqv[b]);                  /* H button released: its step stops */
    }
}

static void all_notes_off(void)
{
    for (int b = 0; b < NUM_BUTTONS; b++) {
        button_up(b);
        voice_off(&s_seqv[b]);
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
        if (ch == DRUM_CHANNEL) {
            s_ch10_patch = s.preset.v[P_PATCH][b];
        }
    }
    OUT_CC(ch, 7, 127);            /* channel volume full: loudness comes from each button's velocity */
}

/* One program/volume per channel: like the original sketch, when several
 * buttons share a channel the last one's settings win. */
static void out_slot_sounds(void)
{
    int last[16];
    s_ch10_patch = -1;             /* the synth may have been reset: send the kit again when needed */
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

/* ---- Sequencer: 32 steps of 16th notes (2 bars), looping ---- */
static int64_t step_period_us(void)
{
    int bpm = (s.sync_mode == SYNC_FOLLOWER && s.sync_leader) ? s.sync_bpm : s.preset.bpm;
    bpm = bpm < BPM_MIN ? BPM_MIN : bpm > BPM_MAX ? BPM_MAX : bpm;
    return 60LL * 1000000 / bpm / 4;            /* a 16th note */
}

/* Arm the gate timer for the earliest pending note-off */
static void schedule_gate(void)
{
    int64_t next = 0;
    for (int b = 0; b < NUM_BUTTONS; b++) {
        if (s_off_at[b] && (!next || s_off_at[b] < next)) {
            next = s_off_at[b];
        }
    }
    esp_timer_stop(s_gate_timer);
    if (next) {
        int64_t wait = next - esp_timer_get_time();
        esp_timer_start_once(s_gate_timer, wait > 100 ? wait : 100);
    }
}

/* Gate timer: end the notes whose share of the step (G%) is over */
static void seq_gate(void)
{
    int64_t now = esp_timer_get_time();
    for (int b = 0; b < NUM_BUTTONS; b++) {
        if (s_off_at[b] && s_off_at[b] <= now + 500) {
            voice_off(&s_seqv[b]);
            s_off_at[b] = 0;
        }
    }
    schedule_gate();
}

/* Next step: end the previous step's notes, start this step's. Each
 * button's notes sound for its gate % of the step (100 % = until the next). */
static void seq_tick(void)
{
    s_seq_step = (s_seq_step + 1) % NUM_STEPS;
    if (s_seq_step == 0 && s.seq_beat >= 0) {
        s.seq_pass = (s.seq_pass + 1) % SEQ_PASSES;    /* next of the 4 repeats */
    }
    const int64_t now = esp_timer_get_time(), period = step_period_us();
    for (int b = 0; b < NUM_BUTTONS; b++) {
        voice_off(&s_seqv[b]);
        s_off_at[b] = 0;
    }
    for (int b = 0; b < NUM_BUTTONS; b++) {
        if (seq_step_plays(s.preset.seq[b][s_seq_step], s.seq_pass) && seq_row_plays(b)) {
            if (s.preset.seq_drum[b]) {            /* sequencer notes: their own velocity */
                voice_on_drum(&s_seqv[b], s.preset.seq_drum[b], s.preset.seq_vel[b], s.preset.seq_kit[b]);
            } else {
                voice_on_vel(&s_seqv[b], b, s.preset.seq_vel[b]);
            }
            uint8_t g = s.preset.seq_gate[b];
            s_off_at[b] = now + period * (g ? g : SEQ_GATE_MIN) / 100;   /* 5-95 % of the step */
        }
    }
    schedule_gate();
    s.seq_beat = s_seq_step / 4;
}

/* Arm the step timer for s_next_at */
static void arm_step_timer(void)
{
    esp_timer_stop(s_seq_timer);
    const int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&s_tick_mux);
    if (s_next_at < now + 200) {
        s_next_at = now + 200;
    }
    const int64_t wait = s_next_at - now;
    portEXIT_CRITICAL(&s_tick_mux);
    esp_timer_start_once(s_seq_timer, wait);
}

static void sync_send_state(void);

static void seq_start(void)
{
    s.seq_playing = true;
    s.seq_pass = 0;
    s.seq_beat = -1;
    s_seq_step = -1;
    const int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&s_tick_mux);
    s_period_us = step_period_us();
    s_tick_at = now;
    s_next_at = now + s_period_us;
    portEXIT_CRITICAL(&s_tick_mux);
    seq_tick();                                 /* step 1 right away */
    arm_step_timer();
    if (s.sync_mode == SYNC_LEADER) {
        sync_send_state();
    }
}

static void seq_stop(void)
{
    esp_timer_stop(s_seq_timer);
    esp_timer_stop(s_gate_timer);
    for (int b = 0; b < NUM_BUTTONS; b++) {
        voice_off(&s_seqv[b]);
        s_off_at[b] = 0;
    }
    s.seq_playing = false;
    s.seq_beat = -1;
    s.seq_pass = 0;
    s_seq_step = -1;
    if (s.sync_mode == SYNC_LEADER) {
        sync_send_state();                      /* followers stop too */
    }
}

/* The tempo changed (BPM edit, or another slot loaded): apply it now */
static void seq_tempo_changed(void)
{
    const int64_t period = step_period_us();
    portENTER_CRITICAL(&s_tick_mux);
    bool changed = period != s_period_us;
    s_period_us = period;
    s_next_at = s_tick_at + period;             /* the current step gets the new length */
    portEXIT_CRITICAL(&s_tick_mux);
    if (s.seq_playing && changed) {
        arm_step_timer();
    }
}

/* ---- Sync between boards ---- */
#define SYNC_LATENCY_US   1000                  /* typical ESP-NOW delivery time */
#define SYNC_TIMEOUT_US   1500000               /* no packets this long: leader gone */
#define SYNC_ROUND        4                     /* packets per timing correction */

/* Leader: tell followers where we are (after each step, and as a heartbeat) */
static void sync_send_state(void)
{
    sync_pkt_t p = {0};
    p.playing = s.seq_playing;
    p.bpm = (uint16_t)s.preset.bpm;
    if (s.seq_playing && s_seq_step >= 0) {
        portENTER_CRITICAL(&s_tick_mux);
        int64_t since = esp_timer_get_time() - s_tick_at;
        portEXIT_CRITICAL(&s_tick_mux);
        p.step = (uint8_t)s_seq_step;
        p.pass = (uint8_t)s.seq_pass;
        p.since_us = since > 0 ? (uint32_t)since : 0;
    }
    sync_send(&p);
}

/* Follower: start playing in step with the leader. Its step `step` started at
 * `lead_at` (our clock); we pick up at the next step boundary. */
static void sync_join(const sync_pkt_t *p, int64_t lead_at)
{
    const int64_t now = esp_timer_get_time(), period = step_period_us();
    int step = p->step % NUM_STEPS, pass = p->pass % SEQ_PASSES;
    int64_t next = lead_at + period;
    while (next < now + 500) {                  /* a late packet: skip ahead */
        next += period;
        if (++step == NUM_STEPS) {
            step = 0;
            pass = (pass + 1) % SEQ_PASSES;
        }
    }
    s.seq_playing = true;
    s_seq_step = step;                          /* the next tick plays step + 1 */
    s.seq_pass = pass;
    s.seq_beat = step / 4;
    portENTER_CRITICAL(&s_tick_mux);
    s_period_us = period;
    s_tick_at = next - period;
    s_next_at = next;
    portEXIT_CRITICAL(&s_tick_mux);
    s_sync_err_n = 0;
    arm_step_timer();
}

static void sync_rx(const sync_pkt_t *p, int64_t rx_us)
{
    if (s.sync_mode != SYNC_FOLLOWER) {
        return;
    }
    s_sync_last_rx = rx_us;
    s.sync_leader = true;
    int bpm = p->bpm < BPM_MIN ? BPM_MIN : p->bpm > BPM_MAX ? BPM_MAX : p->bpm;
    if (bpm != s.sync_bpm) {
        s.sync_bpm = bpm;
        seq_tempo_changed();
    }
    s.sync_leader_playing = p->playing;
    if (!p->playing || !s.sync_joined) {
        if (s.seq_playing) {
            seq_stop();
        }
        return;
    }
    const int64_t period = step_period_us();
    const int64_t lead_at = rx_us - (int64_t)p->since_us - SYNC_LATENCY_US;
    if (!s.seq_playing) {
        sync_join(p, lead_at);
        return;
    }
    /* Where our own timeline puts the leader's step */
    portENTER_CRITICAL(&s_tick_mux);
    const int64_t tick_at = s_tick_at;
    portEXIT_CRITICAL(&s_tick_mux);
    int d = ((int)(p->step % NUM_STEPS) - s_seq_step + NUM_STEPS) % NUM_STEPS;
    if (d >= NUM_STEPS / 2) {
        d -= NUM_STEPS;
    }
    const int64_t err = lead_at - (tick_at + d * period);   /* > 0: we're early */
    if (d < -2 || d > 2 || err > period / 2 || err < -period / 2) {
        sync_join(p, lead_at);                  /* lost: start again in step */
        return;
    }
    if (d == 0) {
        s.seq_pass = p->pass % SEQ_PASSES;
    }
    /* Packets can only arrive late, never early: the smallest error of a
     * few is the true offset. Correct half of it each round. */
    if (s_sync_err_n == 0 || err < s_sync_err_min) {
        s_sync_err_min = err;
    }
    if (++s_sync_err_n >= SYNC_ROUND) {
        portENTER_CRITICAL(&s_tick_mux);
        s_next_at += s_sync_err_min / 2;
        portEXIT_CRITICAL(&s_tick_mux);
        arm_step_timer();
        s_sync_err_n = 0;
    }
}

/* Every 250 ms: leaders send a heartbeat while stopped, followers notice a
 * leader that has gone quiet */
static void sync_heartbeat(void)
{
    if (s.sync_mode == SYNC_LEADER && !s.seq_playing) {
        sync_send_state();
    } else if (s.sync_mode == SYNC_FOLLOWER && s.sync_leader &&
               esp_timer_get_time() - s_sync_last_rx > SYNC_TIMEOUT_US) {
        s.sync_leader = false;
        s.sync_leader_playing = false;
        if (s.seq_playing) {
            seq_stop();
        }
        seq_tempo_changed();                    /* back to this slot's own BPM */
    }
}

static void show_msg(ble_msg_t m);

static void set_sync_mode(sync_mode_t m)
{
    seq_stop();
    s.sync_mode = m;
    s.sync_leader = false;
    s.sync_leader_playing = false;
    s.sync_joined = true;
    s_sync_err_n = 0;
    sync_set_low_latency(m == SYNC_FOLLOWER);
    presets_set_setting("sync", m);
    if (m != SYNC_OFF) {
        wifi_radio_on();                        /* ESP-NOW needs the radio, not a network */
    }
    show_msg(m == SYNC_LEADER ? MSG_SYNC_LEADER : m == SYNC_FOLLOWER ? MSG_SYNC_FOLLOWER : MSG_SYNC_OFF);
}

static void set_bpm(int bpm)
{
    bpm = bpm < BPM_MIN ? BPM_MIN : bpm > BPM_MAX ? BPM_MAX : bpm;
    if (bpm == s.preset.bpm) {
        return;
    }
    s.preset.bpm = (uint16_t)bpm;               /* part of the slot: saved with its other edits */
    s.dirty = true;
    seq_tempo_changed();
}

/* Keys in sequencer mode; returns false for keys handled as usual */
static bool handle_seq_key(uint8_t key, bool repeat)
{
    const bool table = (s.view == VIEW_TABLE);
    const int b = s.sel_row;
    switch (key) {
    case CARDKB_KEY_FN:                                 /* up   (EDIT: step - + 0 ... F / A) */
    case CARDKB_KEY_SYM:                                /* down (EDIT: off / H) */
        if (!table) return true;
        if (s.edit) {
            const bool on = (key == CARDKB_KEY_FN);
            if (s.seq_col < NUM_STEPS) {
                /* up goes - -> + -> 0 -> 1 ... -> 9 -> A ... -> F, down goes back to - */
                uint8_t *step = &s.preset.seq[b][s.seq_col];
                int idx = *step == SEQ_OFF ? 0 : *step == SEQ_ON ? 1 : 2 + (*step & SEQ_PASS_MASK);
                idx += on ? 1 : -1;
                idx = idx < 0 ? 0 : idx > 17 ? 17 : idx;
                uint8_t v = idx == 0 ? SEQ_OFF : idx == 1 ? SEQ_ON : (SEQ_HEX | (idx - 2));
                if (v != *step) {
                    *step = v;
                    s.dirty = true;
                }
            } else if (s.seq_col == SEQ_COL_VEL) {
                int v = s.preset.seq_vel[b] + (on ? 1 : -1);    /* steps of 1 */
                v = v < 0 ? 0 : v > 127 ? 127 : v;
                if (v != s.preset.seq_vel[b]) {
                    s.preset.seq_vel[b] = (uint8_t)v;
                    s.dirty = true;
                }
            } else if (s.seq_col == SEQ_COL_DRUM) {
                /* B (0) <-> 21 ... 88 */
                int d = s.preset.seq_drum[b];
                if (on) {
                    d = d == 0 ? SEQ_DRUM_MIN : d < SEQ_DRUM_MAX ? d + 1 : d;
                } else {
                    d = d <= SEQ_DRUM_MIN ? 0 : d - 1;
                }
                if (d != s.preset.seq_drum[b]) {
                    s.preset.seq_drum[b] = (uint8_t)d;
                    s.dirty = true;
                }
            } else if (s.seq_col == SEQ_COL_KIT) {
                /* 1 -> 2 -> 9 -> 17 -> 25 -> 26 -> 27 -> 33 -> 41 -> 49 -> 57 (up), and back */
                int i = seq_kit_index(s.preset.seq_kit[b]);
                int k = seq_kit_at(i < 0 ? 0 : i + (on ? 1 : -1));
                if (k != s.preset.seq_kit[b]) {
                    s.preset.seq_kit[b] = (uint8_t)k;
                    s.dirty = true;
                }
            } else if (s.seq_col == SEQ_COL_GATE) {
                int g = s.preset.seq_gate[b] + (on ? SEQ_GATE_STEP : -SEQ_GATE_STEP);
                g = g < SEQ_GATE_MIN ? SEQ_GATE_MIN : g > SEQ_GATE_MAX ? SEQ_GATE_MAX : g;
                if (g != s.preset.seq_gate[b]) {
                    s.preset.seq_gate[b] = (uint8_t)g;
                    s.dirty = true;
                }
            } else {
                seq_change_mode(b, on ? -1 : 1);
            }
        } else {
            s.sel_row = (s.sel_row + (key == CARDKB_KEY_FN ? NUM_BUTTONS - 1 : 1)) % NUM_BUTTONS;
        }
        return true;
    case CARDKB_KEY_W:                                  /* left */
    case CARDKB_KEY_2:                                  /* right */
        if (!table) return true;
        if (repeat) {                                   /* held: glide along the 32 steps only */
            bool right = key == CARDKB_KEY_2;
            if (s.seq_col < NUM_STEPS && (right ? s.seq_col < NUM_STEPS - 1 : s.seq_col > 0)) {
                s.seq_col += right ? 1 : -1;
            }
            return true;                                /* never off the steps page while held */
        }
        if (key == CARDKB_KEY_2 && s.seq_col == SEQ_COLS - 1) {
            s.seq_mode = false;                         /* right of DR: back to N1 */
            s.sel_col[VIEW_TABLE] = 0;
        } else if (key == CARDKB_KEY_W && s.seq_col == 0) {
            s.seq_mode = false;                         /* left of step 1: back to VEL */
            s.sel_col[VIEW_TABLE] = app_view_cols(VIEW_TABLE) - 1;
        } else {
            s.seq_col += (key == CARDKB_KEY_2) ? 1 : -1;
        }
        return true;
    case APP_KEY_GPIO0:                                 /* edit mode on/off */
        if (table && !repeat) s.edit = !s.edit;
        return true;
    case CARDKB_KEY_Q:                                  /* EDIT: BPM - (navigate: nothing) */
    case CARDKB_KEY_1:                                  /* EDIT: BPM + */
        if (s.edit) set_bpm(s.preset.bpm + (key == CARDKB_KEY_1 ? 1 : -1));
        return true;
    default:
        return false;
    }
}

/* ---- Slots ---- */
static void show_msg(ble_msg_t m)
{
    s.ble_msg = m;
    esp_timer_stop(s_msg_timer);
    esp_timer_start_once(s_msg_timer, BLE_MSG_SHOW_MS * 1000);
}

/* ---- Performance mode ----
 * A held for 1 s switches it on / off. Only the pitch can be edited (GPIO0,
 * then up / down), which transposes every note of the slot in RAM (not
 * buttons on channel 10). The 4x4 grid only shows the buttons' A/H/T/O modes. Leaving the mode puts the notes back unless
 * they were saved (GPIO14 held 5 s). */
#define A_HOLD_MS   1000
#define PITCH_MAX   48
static bool s_a_down, s_a_long;                   /* A key held / its long press used */
static uint16_t s_perf_base[4][NUM_BUTTONS];      /* the notes at pitch 0 (same type as preset.v) */
static bool s_perf_base_dirty;                    /* s.dirty at pitch 0 */
static uint16_t s_perf_base_bpm;                  /* the tempo when the base was taken */
static void load_slot(int slot);
static void request_slot(int slot);

/* The current notes become pitch 0 (entering the mode, slot loaded, saved) */
static void perf_rebase(void)
{
    _Static_assert(sizeof(s_perf_base) == 4 * sizeof(s.preset.v[0]), "s_perf_base must match preset.v");
    memcpy(s_perf_base, &s.preset.v[P_NOTE0], sizeof(s_perf_base));
    s_perf_base_dirty = s.dirty;
    s_perf_base_bpm = s.preset.bpm;
    s.pitch = 0;
}

/* Dirty only if something besides the performance pitch / tempo changed them */
static void perf_update_dirty(void)
{
    s.dirty = s_perf_base_dirty || s.pitch != 0 || s.preset.bpm != s_perf_base_bpm;
}

/* True if the pitch and tempo are the only unsaved changes */
static bool perf_only_pitch_bpm(void)
{
    return s.perf && !s_perf_base_dirty;
}

/* A note moved by `pitch` semitones; folded back by octaves to stay in range */
static uint8_t transpose(uint8_t note, int pitch)
{
    if (note < NOTE_MIN) {
        return note;                              /* no note */
    }
    int v = note + pitch;
    while (v > NOTE_MAX) v -= 12;
    while (v < NOTE_MIN) v += 12;
    return (uint8_t)v;
}

/* Set the notes from the pitch-0 notes and s.pitch. Buttons being held
 * are re-struck at once with the new notes. */
static void perf_apply(void)
{
    uint16_t restrike = 0;
    for (int b = 0; b < NUM_BUTTONS; b++) {
        if (s_live[b].on) {
            voice_off(&s_live[b]);
            restrike |= 1u << b;
        }
    }
    for (int b = 0; b < NUM_BUTTONS; b++) {
        if (button_channel(b) == DRUM_CHANNEL) {
            continue;                             /* drums keep their notes */
        }
        for (int k = 0; k < 4; k++) {
            s.preset.v[P_NOTE0 + k][b] = transpose(s_perf_base[k][b], s.pitch);
        }
    }
    perf_update_dirty();
    for (int b = 0; b < NUM_BUTTONS; b++) {
        if (restrike & (1u << b)) {
            voice_on(&s_live[b], b);
        }
    }
}

static void perf_set_pitch(int p)
{
    p = p < -PITCH_MAX ? -PITCH_MAX : p > PITCH_MAX ? PITCH_MAX : p;
    if (p != s.pitch) {
        s.pitch = p;
        perf_apply();
    }
}

static void perf_set_bpm(int bpm)
{
    set_bpm(bpm);
    perf_update_dirty();
}

static void perf_toggle(void)
{
    if (!s.perf) {
        s.perf = true;
        s.edit = false;                           /* no editing in performance mode */
        s.view = VIEW_TABLE;                      /* its own screen; no INFO */
        s_patch_group_row = -1;
        perf_rebase();
        show_msg(MSG_PERF_ON);
    } else {
        perf_set_pitch(0);                        /* unsaved pitch / tempo change: dropped */
        perf_set_bpm(s_perf_base_bpm);
        s.perf = false;
        s.edit = false;                           /* back in NAV */
        for (int b = 0; b < NUM_BUTTONS; b++) {
            if (!seq_row_plays(b)) {
                seq_row_silence(b);               /* H button no longer gated by a hold */
            }
        }
        show_msg(MSG_PERF_OFF);
    }
}

/* Keys in performance mode; returns true if the key was handled here.
 * Only the pitch and tempo can be edited: GPIO0 (E) switches editing on / off,
 * and while editing up / down change the pitch and left / right the tempo
 * (RAM only; dropped on a slot change or when leaving, unless saved). */
static bool handle_perf_key(uint8_t key, bool repeat)
{
    switch (key) {
    case CARDKB_KEY_FN:                                 /* up: pitch +1 (editing) */
    case CARDKB_KEY_SYM:                                /* down: pitch -1 (editing) */
        if (!repeat && s.edit) {
            perf_set_pitch(s.pitch + (key == CARDKB_KEY_FN ? 1 : -1));
        }
        return true;
    case CARDKB_KEY_Q:                                  /* slot - */
    case CARDKB_KEY_1:                                  /* slot + (always, also while playing) */
        if (!repeat) {
            request_slot((s.slot + (key == CARDKB_KEY_1 ? 1 : NUM_SLOTS - 1)) % NUM_SLOTS);
        }
        return true;
    case APP_KEY_GPIO0:                                 /* edit the pitch on / off */
        if (!repeat) {
            s.edit = !s.edit;
        }
        return true;
    case CARDKB_KEY_W:                                  /* left: BPM -1 (editing; hold to repeat) */
    case CARDKB_KEY_2:                                  /* right: BPM +1 */
        if (s.edit) {
            perf_set_bpm(s.preset.bpm + (key == CARDKB_KEY_2 ? 1 : -1));
        }
        return true;
    case CARDKB_KEY_DEL:                                /* no INFO screen */
        return true;
    default:
        return false;                                   /* GPIO14: as usual */
    }
}

/* Edits live only in RAM until GPIO14 is held for 5 s */
static void save_to_flash(void)
{
    if (!s.dirty) {
        show_msg(MSG_NOTHING_TO_SAVE);
    } else if (presets_save(s.slot, &s.preset)) {
        s.dirty = false;
        if (s.perf) {
            perf_rebase();                      /* the saved notes are the new pitch 0 */
        }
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
    seq_tempo_changed();                        /* each slot has its own BPM */
}

static void load_slot(int slot)
{
    /* unsaved edits are dropped; an unsaved pitch change alone (performance
     * mode) is dropped silently */
    bool discarded = s.dirty && !perf_only_pitch_bpm();
    s_patch_group_row = -1;
    all_notes_off();
    s.seq_on = 0;                           /* toggle buttons start off in every slot */
    s.slot = slot;
    load_preset();
    presets_set_last_slot(slot);
    out_slot_sounds();
    s.dirty = false;
    if (s.perf) {
        perf_rebase();                      /* a new slot starts at pitch 0 */
    }
    if (discarded) {
        show_msg(MSG_DISCARDED);
    }
}

/* Change slot; with unsaved edits, ask first ("Edits will be discarded":
 * Cancel / Continue with the arrows, # to confirm). In performance mode an
 * unsaved pitch change alone is dropped without asking. */
static int s_confirm_slot;

static void request_slot(int slot)
{
    const bool only_pitch = perf_only_pitch_bpm();    /* pitch / tempo are the only changes */
    if (s.dirty && !only_pitch) {
        s_confirm_slot = slot;
        s.confirm = true;
        s.confirm_sel = 0;                  /* Cancel first: the safe choice */
        return;
    }
    s.edit = false;                         /* performance mode: the new slot starts in NAV */
    load_slot(slot);
}

static void confirm_choose(void)
{
    s.confirm = false;
    if (s.confirm_sel == 1) {               /* Continue: drop the edits */
        s.edit = false;
        load_slot(s_confirm_slot);
    }
}

/* # (A) in edit mode: drop all unsaved edits of the slot. Performance-mode
 * pitch / tempo changes alone are dropped at once; anything else asks first
 * (the "Edits will be discarded" dialog), then reloads the slot. */
static void discard_edits(void)
{
    if (!s.dirty) {
        return;                             /* nothing to drop */
    }
    if (perf_only_pitch_bpm()) {
        perf_set_pitch(0);
        perf_set_bpm(s_perf_base_bpm);
        s.edit = false;
        show_msg(MSG_DISCARDED);
        return;
    }
    request_slot(s.slot);                   /* asks; Continue reloads this slot */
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
            s.preset.v[p][o] = (uint16_t)v;     /* patch: one patch per MIDI channel */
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

/* ---------------- Wi-Fi setup screen ---------------- */

static void on_wifi_scan_done(void);

/* Characters per key: normal, caps, Sym (as printed on the CardKB2) */
static const char TYPE_MAP[CARDKB_NUM_KEYS][3] = {
    [CARDKB_KEY_1] = {'1', '1', '!'}, [CARDKB_KEY_2] = {'2', '2', '@'},
    [CARDKB_KEY_3] = {'3', '3', '#'}, [CARDKB_KEY_4] = {'4', '4', '$'},
    [CARDKB_KEY_5] = {'5', '5', '%'}, [CARDKB_KEY_6] = {'6', '6', '^'},
    [CARDKB_KEY_7] = {'7', '7', '&'}, [CARDKB_KEY_8] = {'8', '8', '*'},
    [CARDKB_KEY_9] = {'9', '9', '('}, [CARDKB_KEY_0] = {'0', '0', ')'},
    [CARDKB_KEY_Q] = {'q', 'Q', '~'}, [CARDKB_KEY_W] = {'w', 'W', '`'},
    [CARDKB_KEY_E] = {'e', 'E', '?'}, [CARDKB_KEY_R] = {'r', 'R', '\\'},
    [CARDKB_KEY_T] = {'t', 'T', '/'}, [CARDKB_KEY_Y] = {'y', 'Y', '|'},
    [CARDKB_KEY_U] = {'u', 'U', '_'}, [CARDKB_KEY_I] = {'i', 'I', '-'},
    [CARDKB_KEY_O] = {'o', 'O', '+'}, [CARDKB_KEY_P] = {'p', 'P', '='},
    [CARDKB_KEY_A] = {'a', 'A', '{'}, [CARDKB_KEY_S] = {'s', 'S', '}'},
    [CARDKB_KEY_D] = {'d', 'D', '^'}, [CARDKB_KEY_F] = {'f', 'F', '['},
    [CARDKB_KEY_G] = {'g', 'G', ']'}, [CARDKB_KEY_H] = {'h', 'H', '"'},
    [CARDKB_KEY_J] = {'j', 'J', '\''}, [CARDKB_KEY_K] = {'k', 'K', ';'},
    [CARDKB_KEY_L] = {'l', 'L', ':'},
    [CARDKB_KEY_Z] = {'z', 'Z', 'z'}, [CARDKB_KEY_X] = {'x', 'X', 'x'},
    [CARDKB_KEY_C] = {'c', 'C', 'c'}, [CARDKB_KEY_V] = {'v', 'V', '<'},
    [CARDKB_KEY_B] = {'b', 'B', '>'}, [CARDKB_KEY_N] = {'n', 'N', ','},
    [CARDKB_KEY_M] = {'m', 'M', '.'}, [CARDKB_KEY_SPACE] = {' ', ' ', ' '},
};

static void wset_open(void)
{
    wset_t *w = &s.wset;
    memset(w, 0, sizeof(*w));
    w->on = true;
    w->typing = -1;
    strlcpy(w->ssid, wifi_ssid(), sizeof(w->ssid));
    strlcpy(w->pass, wifi_password(), sizeof(w->pass));
    if (wifi_ota_password_saved()) {
        strlcpy(w->ota, wifi_ota_password(), sizeof(w->ota));
    }
    w->row = w->ssid[0] ? WSET_ROW_CONNECT : WSET_ROW_NET;
}

static void wset_start_typing(int row, const char *text)
{
    wset_t *w = &s.wset;
    w->typing = row;
    strlcpy(w->buf, text, sizeof(w->buf));
    w->sym_held = w->sym_used = w->sym_once = false;
    w->note[0] = 0;
}

static int wset_max_len(int row)
{
    return row == WSET_ROW_NET ? 32 : row == WSET_ROW_PASS ? 63 : 32;
}

static void wset_finish_typing(void)
{
    wset_t *w = &s.wset;
    const int row = w->typing;
    w->typing = -1;
    if (row == WSET_ROW_NET) {
        if (strcmp(w->ssid, w->buf) != 0) {
            strlcpy(w->ssid, w->buf, sizeof(w->ssid));
            w->pass[0] = 0;                     /* new network: type its password */
            w->row = WSET_ROW_PASS;
            wset_start_typing(WSET_ROW_PASS, "");
        }
    } else if (row == WSET_ROW_PASS) {
        strlcpy(w->pass, w->buf, sizeof(w->pass));
        if (w->pass[0] && strlen(w->pass) < 8) {
            strlcpy(w->note, "Passwords have at least 8 characters", sizeof(w->note));
        }
        w->row = WSET_ROW_CONNECT;
    } else if (row == WSET_ROW_OTA) {
        strlcpy(w->ota, w->buf, sizeof(w->ota));
        w->ota_changed = true;
        w->row = WSET_ROW_CONNECT;
    }
}

/* A key while typing */
static void wset_type_key(uint8_t key, cardkb_event_t ev)
{
    wset_t *w = &s.wset;
    if (key == CARDKB_KEY_SYM) {                /* held: symbols; tapped: next key a symbol */
        if (ev == CARDKB_PRESS) {
            w->sym_held = true;
            w->sym_used = false;
        } else if (ev == CARDKB_RELEASE) {
            if (w->sym_held && !w->sym_used) {
                w->sym_once = !w->sym_once;
            }
            w->sym_held = false;
        }
        return;
    }
    if (ev != CARDKB_PRESS) {
        return;
    }
    size_t len = strlen(w->buf);
    switch (key) {
    case CARDKB_KEY_AA:
        w->caps = !w->caps;
        return;
    case CARDKB_KEY_DEL:
        if (len) w->buf[len - 1] = 0;
        return;
    case CARDKB_KEY_ENTER:
        wset_finish_typing();
        return;
    case APP_KEY_GPIO0:                         /* cancel */
        w->typing = -1;
        return;
    default:
        break;
    }
    if (key >= CARDKB_NUM_KEYS) {
        return;
    }
    const bool sym = w->sym_held || w->sym_once;
    const char c = TYPE_MAP[key][sym ? 2 : w->caps ? 1 : 0];
    if (c && (int)len < wset_max_len(w->typing)) {
        w->buf[len] = c;
        w->buf[len + 1] = 0;
    }
    if (w->sym_held) {
        w->sym_used = true;
    }
    w->sym_once = false;
}

static void wset_connect(void)
{
    wset_t *w = &s.wset;
    if (!w->ssid[0]) {
        strlcpy(w->note, "Choose a network first", sizeof(w->note));
        w->row = WSET_ROW_NET;
        return;
    }
    if (w->ota_changed) {
        wifi_set_ota_password(w->ota);
        w->ota_changed = false;
    }
    wifi_set_network(w->ssid, w->pass);         /* saves and (re)joins */
    w->note[0] = 0;
    w->joining = true;                          /* the screen follows the Wi-Fi line */
}

/* A key on the menu or the network list */
static void wset_menu_key(uint8_t key)
{
    wset_t *w = &s.wset;
    if (w->list) {
        switch (key) {
        case CARDKB_KEY_FN:
        case CARDKB_KEY_SYM:
            if (!w->scanning) {
                const int n = w->list_n + 1;    /* + "type a name" */
                w->list_sel = (w->list_sel + (key == CARDKB_KEY_FN ? n - 1 : 1)) % n;
            }
            break;
        case CARDKB_KEY_ENTER:
            if (w->scanning) break;
            w->list = false;
            if (w->list_sel == w->list_n) {     /* hidden network: type its name */
                wset_start_typing(WSET_ROW_NET, "");
            } else {
                const wifi_net_t *n = &w->nets[w->list_sel];
                if (strcmp(n->ssid, w->ssid) != 0) {
                    strlcpy(w->ssid, n->ssid, sizeof(w->ssid));
                    w->pass[0] = 0;
                }
                if (n->open) {
                    w->pass[0] = 0;
                    w->row = WSET_ROW_CONNECT;
                } else {
                    w->row = WSET_ROW_PASS;
                    wset_start_typing(WSET_ROW_PASS, w->pass);
                }
            }
            break;
        case CARDKB_KEY_DEL:
        case APP_KEY_GPIO0:
            w->list = false;
            break;
        }
        return;
    }

    if (w->confirm_forget && key != CARDKB_KEY_ENTER) {
        w->confirm_forget = false;              /* any other key: don't forget */
        w->note[0] = 0;
    }
    switch (key) {
    case CARDKB_KEY_FN:
    case CARDKB_KEY_SYM:
        w->row = (w->row + (key == CARDKB_KEY_FN ? WSET_ROWS - 1 : 1)) % WSET_ROWS;
        break;
    case CARDKB_KEY_ENTER:
        switch (w->row) {
        case WSET_ROW_WIFI:
            wifi_set_enabled(!wifi_enabled());
            strlcpy(w->note, wifi_enabled() ? (w->ssid[0] ? "Wi-Fi on" : "Wi-Fi on: choose a network")
                                            : "Wi-Fi off: not searching", sizeof(w->note));
            break;
        case WSET_ROW_NET:
            w->note[0] = 0;
            w->list = true;
            w->list_n = 0;
            w->list_sel = 0;
            w->scanning = wifi_scan_start(on_wifi_scan_done);
            if (!w->scanning) {
                strlcpy(w->note, "Scan failed: try again", sizeof(w->note));
            }
            break;
        case WSET_ROW_PASS:
            wset_start_typing(WSET_ROW_PASS, w->pass);
            break;
        case WSET_ROW_OTA:
            wset_start_typing(WSET_ROW_OTA, w->ota);
            break;
        case WSET_ROW_CONNECT:
            wset_connect();
            break;
        case WSET_ROW_FORGET:
            if (!w->confirm_forget) {
                w->confirm_forget = true;
                strlcpy(w->note, "Press Enter again to forget", sizeof(w->note));
            } else {
                wifi_forget();
                wset_open();                    /* show what is left (built-in or none) */
                s.wset.row = WSET_ROW_FORGET;
                strlcpy(s.wset.note, "Forgotten", sizeof(s.wset.note));
            }
            break;
        }
        break;
    case CARDKB_KEY_DEL:
    case APP_KEY_GPIO0:
        w->on = false;                          /* back to INFO */
        break;
    }
}

/* Returns false for keys that should still work as usual (panic, releases
 * of play buttons held before the screen opened). */
static bool wset_key(uint8_t key, cardkb_event_t ev)
{
    if (key == APP_KEY_GPIO14 || key == APP_KEY_GPIO14_HOLD) {
        return false;
    }
    if (ev == CARDKB_RELEASE) {
        for (int b = 0; b < NUM_BUTTONS; b++) {
            if (PLAY_KEYS[b] == key && (s.held & (1u << b))) {
                return false;
            }
        }
    }
    if (ev == CARDKB_PRESS) {
        s.wset.joining = false;                 /* any key: drop the Joining / Connected line */
    }
    if (s.wset.typing >= 0) {
        wset_type_key(key, ev);
    } else if (ev == CARDKB_PRESS) {
        wset_menu_key(key);
    }
    return true;
}

static void handle_key(uint8_t key, cardkb_event_t ev)
{
    if (s.wset.on && wset_key(key, ev)) {
        return;
    }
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
    if (key == CARDKB_KEY_A) {          /* short press: note names (EDIT: discard edits); held 1 s: performance mode */
        if (s.confirm) {                /* dialog: # (this key) confirms the choice */
            if (ev == CARDKB_PRESS) {
                esp_timer_stop(s_a_timer);
                s_a_down = false;       /* no note-name change / long press for this press */
                confirm_choose();
            }
            return;
        }
        if (ev == CARDKB_PRESS) {
            s_a_down = true;
            s_a_long = false;
            esp_timer_stop(s_a_timer);
            esp_timer_start_once(s_a_timer, A_HOLD_MS * 1000);
        } else if (ev == CARDKB_RELEASE) {
            esp_timer_stop(s_a_timer);
            if (s_a_down && !s_a_long) {
                if (s.edit) {
                    discard_edits();            /* EDIT: drop all unsaved edits */
                } else {
                    s.note_fmt = (s.note_fmt + 1) % NOTE_FMT_COUNT;   /* 60 -> C4 -> C4 (flats) */
                }
            }
            s_a_down = false;
        }
        return;
    }
    if (ev == CARDKB_RELEASE) {
        return;
    }
    if (s.confirm) {                    /* dialog: left / right choose, panic still works */
        if (key == CARDKB_KEY_W || key == CARDKB_KEY_2) {
            s.confirm_sel = key == CARDKB_KEY_2 ? 1 : 0;
            return;
        }
        if (key != APP_KEY_GPIO14 && key != APP_KEY_GPIO14_HOLD) {
            return;
        }
    }
    if (s.edit && !s.perf && !s.seq_mode) {   /* table EDIT: q <-> w and 1 <-> 2 swap roles (not sequencer / performance) */
        key = key == CARDKB_KEY_Q ? CARDKB_KEY_W : key == CARDKB_KEY_W ? CARDKB_KEY_Q
            : key == CARDKB_KEY_1 ? CARDKB_KEY_2 : key == CARDKB_KEY_2 ? CARDKB_KEY_1 : key;
    }

    const bool repeat = (ev == CARDKB_REPEAT);
    if (key == CARDKB_KEY_AA) {                         /* caps: sequencer play / stop */
        if (repeat) return;
        if (s.sync_mode == SYNC_FOLLOWER && s.sync_leader) {
            s.sync_joined = !s.sync_joined;             /* join / leave the leader */
            if (!s.sync_joined && s.seq_playing) {
                seq_stop();
            }                                           /* joining: at the next packet */
        } else if (s.seq_playing) {
            seq_stop();
        } else {
            seq_start();
        }
        return;
    }
    if (key == CARDKB_KEY_ENTER) {                      /* sync: off -> leader -> follower */
        if (!repeat) set_sync_mode((s.sync_mode + 1) % SYNC_MODE_COUNT);
        return;
    }
    if (key == APP_KEY_GPIO0 && s.view == VIEW_INFO && !s.perf) {
        if (!repeat) wset_open();               /* INFO: Wi-Fi setup screen (also with
                                                   the sequencer screen behind it) */
        return;
    }
    if (s.perf) {
        if (handle_perf_key(key, repeat)) {
            return;
        }
    } else if (s.seq_mode && handle_seq_key(key, repeat)) {
        return;
    }
    const int cols = app_view_cols(s.view);
    const bool notes_col = cols && app_col_param(s.view, s.sel_col[s.view]) <= P_NOTE3;
    int *col = &s.sel_col[s.view];

    switch (key) {
    case CARDKB_KEY_FN:                                 /* up */
    case CARDKB_KEY_SYM:                                /* down */
        if (!cols) break;
        if (s.edit) {
            edit_value(key == CARDKB_KEY_FN ? 1 : -1);  /* fine: +1 / -1 */
        } else {
            s.sel_row = (s.sel_row + (key == CARDKB_KEY_FN ? NUM_BUTTONS - 1 : 1)) % NUM_BUTTONS;
        }
        break;
    case CARDKB_KEY_W:                                  /* left */
    case CARDKB_KEY_2:                                  /* right */
        if (!cols) break;
        if (repeat) break;                              /* one step per press, also in EDIT */
        if (s.edit) {
            int big = notes_col ? 12 : 10;              /* coarse: notes an octave, others 10 */
            edit_value(key == CARDKB_KEY_2 ? big : -big);
        } else if (key == CARDKB_KEY_2 && *col == cols - 1) {
            s.seq_mode = true;                          /* right of VEL: sequencer, step 1 */
            s.seq_col = 0;
        } else if (key == CARDKB_KEY_W && *col == 0) {
            s.seq_mode = true;                          /* left of N1: sequencer, DR column */
            s.seq_col = SEQ_COLS - 1;
        } else {
            *col += (key == CARDKB_KEY_2) ? 1 : -1;
        }
        break;
    case APP_KEY_GPIO0:                                 /* edit mode on/off */
        if (repeat || !cols) break;
        s.edit = !s.edit;                       /* edits stay in RAM until saved */
        s_patch_group_row = -1;
        break;
    case CARDKB_KEY_DEL:                                /* switch view: table <-> INFO */
        if (repeat) break;
        s.edit = false;
        s.view = (s.view + 1) % VIEW_COUNT;
        break;
    case CARDKB_KEY_Q:                                  /* slot - (EDIT: w, column left) */
    case CARDKB_KEY_1:                                  /* slot + (EDIT: 2, column right) */
        if (repeat) break;
        if (s.edit) {                                   /* no slot changes while editing: */
            if (cols) {                                 /* move within N1 ... VEL instead */
                int c = *col + (key == CARDKB_KEY_1 ? 1 : -1);
                *col = c < 0 ? 0 : c > cols - 1 ? cols - 1 : c;
            }
            break;
        }
        request_slot((s.slot + (key == CARDKB_KEY_1 ? 1 : NUM_SLOTS - 1)) % NUM_SLOTS);
        break;
    case APP_KEY_GPIO14:                                /* panic: also stops the sequencer */
        if (!repeat) {
            if (s.sync_mode == SYNC_FOLLOWER && s.sync_leader) {
                s.sync_joined = false;                  /* or it would rejoin at once */
            }
            seq_stop();
            all_notes_off();
            s.seq_on = 0;                           /* toggle buttons off too */
        }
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
    if (!s.midi_connected && !s.usb_connected) {
        s.held = 0;
        memset(s_note_users, 0, sizeof(s_note_users));
        memset(s_live, 0, sizeof(s_live));
        memset(s_seqv, 0, sizeof(s_seqv));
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
                if (s.perf) {
                    perf_rebase();
                }
            }
        } else if (e.type == EVT_WIFI_SCAN) {
            s.wset.scanning = false;
            s.wset.list_n = wifi_scan_results(s.wset.nets, WSET_LIST_MAX);
            s.wset.list_sel = 0;
        } else if (e.type == EVT_A_HOLD) {
            if (s_a_down && !s_a_long) {        /* A still held after 1 s */
                s_a_long = true;
                perf_toggle();
            }
        } else if (e.type == EVT_SEQ_TICK) {
            if (s.seq_playing) {
                seq_tick();
                if (s.sync_mode == SYNC_LEADER) {
                    sync_send_state();
                }
            }
        } else if (e.type == EVT_SYNC_RX) {
            sync_rx(&e.sync, e.t_us);
        } else if (e.type == EVT_SYNC_HB) {
            sync_heartbeat();
        } else if (e.type == EVT_SEQ_GATE) {
            if (s.seq_playing) {
                seq_gate();
            }
        } else if (e.type == EVT_USB_STATUS) {
            all_notes_off();                    /* notes started on the other output */
            s.usb_connected = e.usb;
            if (e.usb) {
                out_slot_sounds();              /* send the patches to the computer */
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
            if (usb_midi_ready()) {
                usb_midi_send(s_out, s_out_len);    /* USB MIDI on and a computer connected */
            } else {
                ble_midi_send(s_out, s_out_len);
            }
            if (e.type == EVT_KEY) {
                ESP_LOGI(TAG, "key %u %s -> MIDI sent %lld us after the key event",
                         e.key, e.key_event == CARDKB_PRESS ? "down" : "up",
                         esp_timer_get_time() - e.t_us);
            }
        }
        /* Only redraw if something on screen changed */
        if ((e.type != EVT_KEY && e.type != EVT_SEQ_TICK && e.type != EVT_SEQ_GATE &&
             e.type != EVT_SYNC_RX && e.type != EVT_SYNC_HB) ||
            memcmp(&before, &s, sizeof(s)) != 0) {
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

static void on_usb_status(bool mounted)
{
    app_evt_t e = {.type = EVT_USB_STATUS, .usb = mounted};
    xQueueSend(s_queue, &e, portMAX_DELAY);
}

static void on_msg_timer(void *arg)
{
    app_evt_t e = {.type = EVT_MSG_TIMEOUT};
    xQueueSend(s_queue, &e, 0);
}

/* Step timer: re-arm for the next step straight away (from the timer task,
 * so the timing doesn't depend on the app task), then hand the step over */
static void on_seq_timer(void *arg)
{
    const int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&s_tick_mux);
    s_tick_at = s_next_at;
    s_next_at += s_period_us;
    if (s_next_at < now + 200) {
        s_next_at = now + 200;
    }
    const int64_t wait = s_next_at - now;
    portEXIT_CRITICAL(&s_tick_mux);
    esp_timer_start_once(s_seq_timer, wait);
    app_evt_t e = {.type = EVT_SEQ_TICK};
    xQueueSend(s_queue, &e, 0);
}

static void on_sync_timer(void *arg)
{
    app_evt_t e = {.type = EVT_SYNC_HB};
    xQueueSend(s_queue, &e, 0);
}

static void on_sync_rx(const sync_pkt_t *pkt, int64_t rx_us)
{
    app_evt_t e = {.type = EVT_SYNC_RX, .t_us = rx_us, .sync = *pkt};
    xQueueSend(s_queue, &e, 0);
}

void app_sync_start(void)
{
    sync_set_low_latency(s.sync_mode == SYNC_FOLLOWER);
    if (sync_start(on_sync_rx)) {
        esp_timer_start_periodic(s_sync_timer, 250 * 1000);
    }
}

static void on_wifi_scan_done(void)
{
    app_evt_t e = {.type = EVT_WIFI_SCAN};
    xQueueSend(s_queue, &e, 0);
}

static void on_a_timer(void *arg)
{
    app_evt_t e = {.type = EVT_A_HOLD};
    xQueueSend(s_queue, &e, 0);
}

static void on_gate_timer(void *arg)
{
    app_evt_t e = {.type = EVT_SEQ_GATE};
    xQueueSend(s_queue, &e, 0);
}

void app_on_key(uint8_t key_id, cardkb_event_t event)
{
    /* Auto-repeat is only used by BPM -/+ (q/1) and, on the sequencer's
     * steps page, left/right (w/2). (Fn/Sym never repeat: the keyboard
     * doesn't send repeats for them.) Drop all other repeats here so they
     * never queue up in front of a key release. */
    if (event == CARDKB_REPEAT && key_id != CARDKB_KEY_Q && key_id != CARDKB_KEY_1 &&
        key_id != CARDKB_KEY_W && key_id != CARDKB_KEY_2) {     /* w/2: sequencer steps */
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

void app_start(bool usb_midi)
{
    s_queue = xQueueCreate(32, sizeof(app_evt_t));
    const esp_timer_create_args_t targs = {.callback = on_msg_timer, .name = "ble_msg"};
    ESP_ERROR_CHECK(esp_timer_create(&targs, &s_msg_timer));
    const esp_timer_create_args_t seq_args = {.callback = on_seq_timer, .name = "seq"};
    ESP_ERROR_CHECK(esp_timer_create(&seq_args, &s_seq_timer));
    const esp_timer_create_args_t gate_args = {.callback = on_gate_timer, .name = "gate"};
    ESP_ERROR_CHECK(esp_timer_create(&gate_args, &s_gate_timer));
    const esp_timer_create_args_t a_args = {.callback = on_a_timer, .name = "a_hold"};
    ESP_ERROR_CHECK(esp_timer_create(&a_args, &s_a_timer));
    const esp_timer_create_args_t sync_args = {.callback = on_sync_timer, .name = "sync"};
    ESP_ERROR_CHECK(esp_timer_create(&sync_args, &s_sync_timer));

    ui_lock();
    s.slot = presets_get_last_slot();
    load_preset();
    s.note_fmt = NOTE_FMT_SHARP;
    s.seq_beat = -1;
    int sm = presets_get_setting("sync", SYNC_OFF);
    s.sync_mode = (sm >= 0 && sm < SYNC_MODE_COUNT) ? (sync_mode_t)sm : SYNC_OFF;
    s.sync_joined = true;
    s.sync_bpm = s.preset.bpm;
    if (usb_midi) {
        s.usb_midi = usb_midi_start(wifi_ble_name(), on_usb_status);
        if (s.usb_midi) {
            show_msg(MSG_USB_MIDI);
        }
    }
    ui_unlock();
    ui_redraw();

    presets_set_changed_cb(on_slot_file_changed);
    xTaskCreate(app_task, "app", 4096, NULL, 7, NULL);
    ble_midi_init(wifi_ble_name(), on_midi_status);
}
