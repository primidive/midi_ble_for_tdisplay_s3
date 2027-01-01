/*
 * Preset slots, stored as editable text files slot01.txt-slot32.txt in a
 * FAT file system on the "storage" flash partition (also viewable and
 * editable from the web page at http://<device>/presets). Files missing on
 * start-up are created from midi_init.h, which is also the fallback if a
 * file can't be read.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NUM_BUTTONS   16
#define NUM_PARAMS    8
#define NUM_SLOTS     32

/* Parameters (in the same order as the columns of midi_init.h) */
enum {
    P_NOTE0 = 0,    /* up to 4 notes per button (chord) */
    P_NOTE1,
    P_NOTE2,
    P_NOTE3,
    P_PATCH,        /* 1-128 = program 1-128; 129-PATCH_MAX = extra patch table entry */
    P_CHANNEL,      /* MIDI channel 1-16 */
    P_VOL,          /* note velocity 0-127 (0 = silent) */
    P_ARP,          /* reserved (unused, as in the original) */
};

/* A note value of NOTE_NONE (or below NOTE_MIN) means "no note" */
#define NOTE_NONE     20
#define NOTE_MIN      21    /* A0  */
#define NOTE_MAX      108   /* C8  */
#define PATCH_MIN     1
#define PATCH_MAX     271   /* 128 + the entries in patch_array (midi_init.h) */
#define PATCH_EXTRA   129   /* first patch number that maps to the extra table */

#define PRESET_TITLE_MAX  31       /* song title length (characters) */

#define NUM_STEPS         32        /* sequencer steps per button (16th notes = 2 bars) */
#define NUM_STEPS_OLD     16        /* files from before: 16 steps, repeated to fill 32 */

typedef struct {
    uint16_t v[NUM_PARAMS][NUM_BUTTONS];   /* 16 bits: patches go above 255 */
    char title[PRESET_TITLE_MAX + 1];   /* song title, shown at the top of the screen */
    uint16_t bpm;                       /* sequencer tempo for this song */
    uint8_t seq[NUM_BUTTONS][NUM_STEPS];/* sequencer steps, see SEQ_* below */
    uint16_t seq_auto;                  /* bit per button: 1 = plays by itself (A),
                                           0 = only while the button is held (H) */
    uint16_t seq_toggle;                /* bit per button: 1 = toggle (T): a press on the
                                           sequencer screen turns it on / off (its
                                           seq_auto bit is then 0) */
    uint16_t seq_off;                   /* bit per button: 1 = off (O): its steps never
                                           play and it plays its chord when pressed, on
                                           every screen (seq_auto and seq_toggle bits 0) */
    uint8_t seq_gate[NUM_BUTTONS];      /* % of each step its notes sound (5-95, steps of 5) */
    uint8_t seq_drum[NUM_BUTTONS];      /* 0 = steps play the button's notes (B);
                                           21-88 = steps play this drum note on channel 10 */
    uint8_t seq_vel[NUM_BUTTONS];       /* velocity of the sequencer's notes (0-127, 0 = silent) */
    uint8_t seq_kit[NUM_BUTTONS];       /* drum kit (patch number, one of SEQ_KITS) for DR notes;
                                           no effect when DR is B */
} preset_t;

/* A sequencer step: which of the 4 passes of the 32 steps it plays in.
 * Bits 0-3 = passes (bit 3 = 1st pass ... bit 0 = 4th pass); bit 4 = shown
 * as a hex digit 0-F rather than '-' (never) / '+' (every pass). */
#define SEQ_PASSES        4
#define SEQ_OFF           0x00      /* '-' */
#define SEQ_ON            0x0F      /* '+' */
#define SEQ_HEX           0x10      /* flag: shown as 0-F */
#define SEQ_PASS_MASK     0x0F
static inline bool seq_step_plays(uint8_t v, int pass)    /* pass 0-3 */
{
    return v & (0x8 >> pass);
}
static inline char seq_step_char(uint8_t v)
{
    if (v & SEQ_HEX) {
        return "0123456789ABCDEF"[v & SEQ_PASS_MASK];
    }
    return (v & SEQ_PASS_MASK) ? '+' : '-';
}

#define SEQ_DRUM_MIN      21
#define SEQ_DRUM_MAX      88
#define DRUM_CHANNEL      9         /* MIDI channel 10 (0-based) */

/* Drum kits the KIT column offers (patch numbers on channel 10: Standard,
 * Standard 2, Room, Power, Electronic, 808/909, Dance, Jazz, Brush,
 * Orchestral, SFX) */
#define SEQ_KIT_LIST      {1, 2, 9, 17, 25, 26, 27, 33, 41, 49, 57}
#define SEQ_KIT_COUNT     11
#define SEQ_KIT_DEFAULT   1
/* Index of `kit` in SEQ_KIT_LIST, or -1 */
static inline int seq_kit_index(int kit)
{
    static const uint8_t kits[SEQ_KIT_COUNT] = SEQ_KIT_LIST;
    for (int i = 0; i < SEQ_KIT_COUNT; i++) {
        if (kits[i] == kit) return i;
    }
    return -1;
}
static inline int seq_kit_at(int i)
{
    static const uint8_t kits[SEQ_KIT_COUNT] = SEQ_KIT_LIST;
    return kits[i < 0 ? 0 : i >= SEQ_KIT_COUNT ? SEQ_KIT_COUNT - 1 : i];
}

#define SEQ_GATE_DEFAULT  25
#define SEQ_GATE_MIN      5
#define SEQ_GATE_MAX      95
#define SEQ_GATE_STEP     5
#define SEQ_VEL_DEFAULT   100
#define SEQ_AUTO_DEFAULT  0xFFFF    /* every button A (plays by itself) */

#define PRESETS_TEXT_MAX  4096    /* largest slot file accepted */

void presets_init(void);
/* Load a slot from its file. If the file is missing or invalid, returns
 * false with the reason in err and fills `out` with the built-in preset. */
bool presets_load(int slot, preset_t *out, char *err, size_t errlen);
/* Save a slot (rewrites its file in the standard layout) */
bool presets_save(int slot, const preset_t *p);
/* Remember / recall the slot selected at power-off */
int presets_get_last_slot(void);

/* Small settings remembered in flash (e.g. "sync" = sequencer sync mode) */
int presets_get_setting(const char *key, int def);
void presets_set_setting(const char *key, int value);
void presets_set_last_slot(int slot);

/* Sequencer tempo range; each slot stores its own (BPM: line, default 120) */
#define BPM_MIN     30
#define BPM_MAX     300
#define BPM_DEFAULT 120

/* Slot files as text (for the web page). read returns the length, or -1. */
int presets_read_text(int slot, char *buf, size_t len);
/* Check and store new text for a slot; false with the reason in err if invalid */
bool presets_write_text(int slot, const char *text, char *err, size_t errlen);
/* Text <-> preset */
size_t presets_format(int slot, const preset_t *p, char *buf, size_t len);
bool presets_parse(const char *text, preset_t *out, char *err, size_t errlen);
/* Called (from the web server task) after a slot file was replaced */
typedef void (*presets_changed_cb_t)(int slot);
void presets_set_changed_cb(presets_changed_cb_t cb);

/* Translate a patch number into program change + bank select.
 * Returns false for patch 0 (no program change). */
bool presets_patch_lookup(int patch, uint8_t *program, uint8_t *bank_msb);
