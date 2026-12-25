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
    P_PATCH,        /* 1-128 = program 1-128; 129-255 = extra patch table entry 1-127 */
    P_CHANNEL,      /* MIDI channel 1-16 */
    P_VOL,          /* note velocity 0-127 (0 = silent) */
    P_ARP,          /* reserved (unused, as in the original) */
};

/* A note value of NOTE_NONE (or below NOTE_MIN) means "no note" */
#define NOTE_NONE     20
#define NOTE_MIN      21    /* A0  */
#define NOTE_MAX      108   /* C8  */
#define PATCH_MIN     1
#define PATCH_MAX     255
#define PATCH_EXTRA   129   /* first patch number that maps to the extra table */

#define PRESET_TITLE_MAX  31       /* song title length (characters) */

typedef struct {
    uint8_t v[NUM_PARAMS][NUM_BUTTONS];
    char title[PRESET_TITLE_MAX + 1];   /* song title, shown at the top of the screen */
} preset_t;

#define PRESETS_TEXT_MAX  2048    /* largest slot file accepted */

void presets_init(void);
/* Load a slot from its file. If the file is missing or invalid, returns
 * false with the reason in err and fills `out` with the built-in preset. */
bool presets_load(int slot, preset_t *out, char *err, size_t errlen);
/* Save a slot (rewrites its file in the standard layout) */
bool presets_save(int slot, const preset_t *p);
/* Remember / recall the slot selected at power-off */
int presets_get_last_slot(void);
void presets_set_last_slot(int slot);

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
bool presets_patch_lookup(uint8_t patch, uint8_t *program, uint8_t *bank_msb);
