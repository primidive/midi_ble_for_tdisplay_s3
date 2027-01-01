#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "nvs.h"
#include "presets.h"

static const char *TAG = "presets";
#define NVS_NS     "midi"
#define MOUNT      "/presets"
#define PART_LABEL "storage"

/* midi_init.h: one [button][column] table per slot, laid out like the
 * screen (columns N1-N4, PAT, CH, VEL) */
#define NUM_COLS   7
#define numButtons NUM_BUTTONS
#define numCols    NUM_COLS
#include "midi_init.h"
#undef numButtons
#undef numCols

typedef const uint16_t factory_table_t[NUM_BUTTONS][NUM_COLS];
static factory_table_t *const s_factory[NUM_SLOTS] = {
    &dataStore1,  &dataStore2,  &dataStore3,  &dataStore4,  &dataStore5,  &dataStore6,  &dataStore7,  &dataStore8,
    &dataStore9,  &dataStore10, &dataStore11, &dataStore12, &dataStore13, &dataStore14, &dataStore15, &dataStore16,
    &dataStore17, &dataStore18, &dataStore19, &dataStore20, &dataStore21, &dataStore22, &dataStore23, &dataStore24,
    &dataStore25, &dataStore26, &dataStore27, &dataStore28, &dataStore29, &dataStore30, &dataStore31, &dataStore32,
};
_Static_assert(P_NOTE0 == 0 && P_NOTE1 == 1 && P_NOTE2 == 2 && P_NOTE3 == 3 &&
               P_PATCH == 4 && P_CHANNEL == 5 && P_VOL == 6,
               "midi_init.h columns must match the P_* parameter order");

static nvs_handle_t s_nvs;
static SemaphoreHandle_t s_lock;          /* file access from the app and web tasks */
static bool s_mounted;
static presets_changed_cb_t s_on_changed;

/* Factory preset for a slot: copy the [button][column] table into the
 * working layout (ARP, which the firmware doesn't use, is 0). */
static void default_title(int slot, preset_t *out)
{
    snprintf(out->title, sizeof(out->title), "%s", songTitles[slot]);   /* from midi_init.h */
}

/* A step character (+ - 0-9 A-F) as a step value; anything else is off */
static uint8_t seq_step_from_char(char c)
{
    if (c == '+') {
        return SEQ_ON;
    }
    if (isxdigit((unsigned char)c)) {
        return SEQ_HEX | (isdigit((unsigned char)c) ? c - '0' : toupper((unsigned char)c) - 'A' + 10);
    }
    return SEQ_OFF;
}

static void factory_preset(int slot, preset_t *out)
{
    memset(out, 0, sizeof(*out));
    default_title(slot, out);
    out->bpm = (slotBPM[slot] >= BPM_MIN && slotBPM[slot] <= BPM_MAX) ? slotBPM[slot] : BPM_DEFAULT;
    out->seq_auto = SEQ_AUTO_DEFAULT;
    memset(out->seq_vel, SEQ_VEL_DEFAULT, sizeof(out->seq_vel));
    memset(out->seq_gate, SEQ_GATE_DEFAULT, sizeof(out->seq_gate));
    memset(out->seq_kit, SEQ_KIT_DEFAULT, sizeof(out->seq_kit));
    for (int b = 0; b < NUM_BUTTONS; b++) {
        for (int c = 0; c < NUM_COLS; c++) {
            out->v[c][b] = (*s_factory[slot])[b][c];
        }
    }
    const seq_init_t *seq = seqStores[slot];        /* sequencer settings, if any */
    for (int b = 0; seq && b < NUM_BUTTONS; b++) {
        const char *st = seq[b].steps;
        int len = st ? (int)strnlen(st, NUM_STEPS) : 0;
        for (int i = 0; len && i < NUM_STEPS; i++) {
            out->seq[b][i] = seq_step_from_char(st[i % len]);   /* shorter: repeated */
        }
        if (seq[b].mode == 'H' || seq[b].mode == 'h') {
            out->seq_auto &= ~(1u << b);
        } else if (seq[b].mode == 'T' || seq[b].mode == 't') {
            out->seq_auto &= ~(1u << b);
            out->seq_toggle |= 1u << b;
        } else if (seq[b].mode == 'O' || seq[b].mode == 'o') {
            out->seq_auto &= ~(1u << b);
            out->seq_off |= 1u << b;
        }
        int g = seq[b].gate;
        out->seq_gate[b] = g < SEQ_GATE_MIN ? SEQ_GATE_MIN : g > SEQ_GATE_MAX ? SEQ_GATE_MAX : g;
        out->seq_drum[b] = (seq[b].drum >= SEQ_DRUM_MIN && seq[b].drum <= SEQ_DRUM_MAX) ? seq[b].drum : 0;
        out->seq_vel[b] = seq[b].vel > 127 ? 127 : seq[b].vel;
        out->seq_kit[b] = seq_kit_index(seq[b].kit) >= 0 ? seq[b].kit : SEQ_KIT_DEFAULT;
    }
}

static void slot_path(int slot, char *path, size_t len)
{
    snprintf(path, len, MOUNT "/slot%02d.txt", slot + 1);
}

/* ---- Text format ----
 *   # comment lines and blank lines are ignored
 *   B1   60  20  20  20   18   1  63      (the "B1" label is optional)
 * 16 rows (buttons 1-16) of 7 numbers: N1 N2 N3 N4 PAT CH VEL */
size_t presets_format(int slot, const preset_t *p, char *buf, size_t len)
{
    size_t n = snprintf(buf, len,
        "# Slot %d - MIDI controller preset (edit and save; rows = buttons 1-16)\n"
        "# N1-N4 = notes 21-108 (20 = no note), PAT = patch 1-128 (129-271 = extra patch\n"
        "# table in midi_init.h, 0 = none), CH = MIDI channel 1-16, VEL = note velocity 0-127 (0 = silent)\n"
        "# TITLE = song name shown at the top of the screen (up to 31 characters)\n"
        "# SEQ = sequencer steps 1-32: + = every time, - = never, or a hex digit 0-F\n"
        "# for which of 4 repeats it plays in (8 = 1st, 4 = 2nd, 2 = 3rd, 1 = 4th;\n"
        "# e.g. A = 1st and 3rd), M = A (plays by itself), H (plays only while the\n"
        "# button is held), T (a press turns it on / off) or O (off: the button just\n"
        "# plays its chord), G%% = how much of each step\n"
        "# the notes sound, 5-95 in steps of 5, DR = what the steps play: B (the button's notes)\n"
        "# or a drum note 21-88 sent on channel 10, KIT = drum kit for DR notes: 1, 2,\n"
        "# 9, 17, 25, 26, 27, 33, 41, 49 or 57 (no effect when DR is B), SVEL = velocity of the\n"
        "# sequencer's notes 0-127 (0 = silent)\n"
        "# BPM = sequencer tempo for this song (30-300)\n"
        "TITLE: %s\n"
        "BPM: %d\n"
        "#      N1   N2   N3   N4  PAT   CH  VEL  %-*s  M   G%%  DR  KIT  SVEL\n", slot + 1, p->title, p->bpm,
        NUM_STEPS, "SEQ");
    for (int b = 0; b < NUM_BUTTONS && n < len; b++) {
        char steps[NUM_STEPS + 1];
        for (int i = 0; i < NUM_STEPS; i++) {
            steps[i] = seq_step_char(p->seq[b][i]);
        }
        steps[NUM_STEPS] = 0;
        char drum[4];
        if (p->seq_drum[b]) {
            snprintf(drum, sizeof(drum), "%d", p->seq_drum[b]);
        } else {
            strcpy(drum, "B");
        }
        n += snprintf(buf + n, len - n, "B%-3d %4d %4d %4d %4d %4d %4d %4d  %s  %c  %3d  %2s  %3d  %4d\n", b + 1,
                      p->v[P_NOTE0][b], p->v[P_NOTE1][b], p->v[P_NOTE2][b], p->v[P_NOTE3][b],
                      p->v[P_PATCH][b], p->v[P_CHANNEL][b], p->v[P_VOL][b],
                      steps, (p->seq_off & (1u << b)) ? 'O' : (p->seq_toggle & (1u << b)) ? 'T'
                             : (p->seq_auto & (1u << b)) ? 'A' : 'H',
                      p->seq_gate[b], drum, p->seq_kit[b],
                      p->seq_vel[b]);
    }
    return n;
}

bool presets_parse(const char *text, preset_t *out, char *err, size_t errlen)
{
    static const int lo[NUM_COLS] = {0, 0, 0, 0, 0, 1, 0};
    static const int hi[NUM_COLS] = {127, 127, 127, 127, PATCH_MAX, 16, 127};
    static const char *const names[NUM_COLS] = {"N1", "N2", "N3", "N4", "PAT", "CH", "VEL"};
    bool seen[NUM_BUTTONS] = {0};
    int next = 0, line_no = 0;

    memset(out, 0, sizeof(*out));
    memset(out->seq_gate, SEQ_GATE_DEFAULT, sizeof(out->seq_gate));
    out->bpm = BPM_DEFAULT;
    out->seq_auto = SEQ_AUTO_DEFAULT;              /* rows without A/H/T/O: A */
    memset(out->seq_vel, SEQ_VEL_DEFAULT, sizeof(out->seq_vel));
    memset(out->seq_kit, SEQ_KIT_DEFAULT, sizeof(out->seq_kit));
    const char *p = text;
    while (*p) {
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        char line[160];
        line_no++;
        if (len >= sizeof(line)) {
            snprintf(err, errlen, "line %d: too long", line_no);
            return false;
        }
        memcpy(line, p, len);
        line[len] = 0;
        p = eol ? eol + 1 : p + len;

        char *s = line;
        while (isspace((unsigned char)*s)) s++;
        if (*s == 0 || *s == '#') {
            continue;
        }
        if (strncasecmp(s, "TITLE", 5) == 0) {           /* TITLE: <song name> */
            char *t = s + 5;
            while (*t == ' ' || *t == '\t') t++;
            if (*t != ':' && *t != '=') {
                snprintf(err, errlen, "line %d: write the title as TITLE: name", line_no);
                return false;
            }
            t++;
            while (isspace((unsigned char)*t)) t++;
            char *e = t + strlen(t);
            while (e > t && isspace((unsigned char)e[-1])) *--e = 0;
            if (strlen(t) > PRESET_TITLE_MAX) {
                snprintf(err, errlen, "line %d: title longer than %d characters", line_no, PRESET_TITLE_MAX);
                return false;
            }
            for (char *c = t; *c; c++) {
                if (*c < 32 || *c > 126) {
                    snprintf(err, errlen, "line %d: title has an unsupported character", line_no);
                    return false;
                }
            }
            strcpy(out->title, t);
            continue;
        }
        if (strncasecmp(s, "BPM", 3) == 0) {             /* BPM: <tempo> */
            char *t = s + 3, *end;
            while (*t == ' ' || *t == '\t') t++;
            if (*t != ':' && *t != '=') {
                snprintf(err, errlen, "line %d: write the tempo as BPM: 120", line_no);
                return false;
            }
            long bpm = strtol(t + 1, &end, 10);
            while (isspace((unsigned char)*end)) end++;
            if (end == t + 1 || (*end && *end != '#') || bpm < BPM_MIN || bpm > BPM_MAX) {
                snprintf(err, errlen, "line %d: BPM must be %d-%d", line_no, BPM_MIN, BPM_MAX);
                return false;
            }
            out->bpm = (uint16_t)bpm;
            continue;
        }
        int b = next;
        if (*s == 'B' || *s == 'b') {                     /* optional "B<n>" label */
            char *end;
            long n = strtol(s + 1, &end, 10);
            if (end == s + 1 || n < 1 || n > NUM_BUTTONS) {
                snprintf(err, errlen, "line %d: bad button label", line_no);
                return false;
            }
            b = (int)n - 1;
            s = end;
        }
        if (b >= NUM_BUTTONS) {
            snprintf(err, errlen, "line %d: more than %d rows", line_no, NUM_BUTTONS);
            return false;
        }
        if (seen[b]) {
            snprintf(err, errlen, "line %d: button %d listed twice", line_no, b + 1);
            return false;
        }
        for (int c = 0; c < NUM_COLS; c++) {
            char *end;
            errno = 0;
            long v = strtol(s, &end, 10);
            if (end == s || errno) {
                snprintf(err, errlen, "line %d (B%d): expected 7 numbers", line_no, b + 1);
                return false;
            }
            if (v < lo[c] || v > hi[c]) {
                snprintf(err, errlen, "line %d (B%d): %s must be %d-%d", line_no, b + 1, names[c], lo[c], hi[c]);
                return false;
            }
            out->v[c][b] = (uint16_t)v;
            s = end;
        }
        while (isspace((unsigned char)*s)) s++;
        size_t tok = strcspn(s, " \t#");
        if (*s == '+' || *s == '-' ||
            ((tok == NUM_STEPS || tok == NUM_STEPS_OLD) && isxdigit((unsigned char)*s))) {
            /* optional sequencer steps: 32 (or, from older files, 16) of + - 0-9 A-F */
            if (tok != NUM_STEPS && tok != NUM_STEPS_OLD) {
                snprintf(err, errlen, "line %d (B%d): SEQ must be 32 of + - or 0-F", line_no, b + 1);
                return false;
            }
            for (int i = 0; i < (int)tok; i++, s++) {
                if (*s == '+' || *s == '-' || isxdigit((unsigned char)*s)) {
                    out->seq[b][i] = seq_step_from_char(*s);
                } else {
                    snprintf(err, errlen, "line %d (B%d): SEQ must be 32 of + - or 0-F", line_no, b + 1);
                    return false;
                }
            }
            for (int i = (int)tok; i < NUM_STEPS; i++) {
                out->seq[b][i] = out->seq[b][i % tok];      /* 16 steps: play them twice */
            }
            while (isspace((unsigned char)*s)) s++;
            if (strchr("AaHhTtOo", *s) && *s) {                 /* optional mode */
                out->seq_toggle &= ~(1u << b);
                out->seq_off &= ~(1u << b);
                if (*s == 'A' || *s == 'a') {
                    out->seq_auto |= 1u << b;
                } else {
                    out->seq_auto &= ~(1u << b);
                    if (*s == 'T' || *s == 't') {
                        out->seq_toggle |= 1u << b;
                    } else if (*s == 'O' || *s == 'o') {
                        out->seq_off |= 1u << b;
                    }
                }
                s++;
                while (isspace((unsigned char)*s)) s++;
                if (isdigit((unsigned char)*s)) {                 /* optional gate % */
                    char *end;
                    long g = strtol(s, &end, 10);
                    if (g < 1 || g > 100) {
                        snprintf(err, errlen, "line %d (B%d): G%% must be %d-%d", line_no, b + 1,
                                 SEQ_GATE_MIN, SEQ_GATE_MAX);
                        return false;
                    }
                    /* nearest step of 5 within 5-95 (older files may have 1-100) */
                    g = (g + SEQ_GATE_STEP / 2) / SEQ_GATE_STEP * SEQ_GATE_STEP;
                    g = g < SEQ_GATE_MIN ? SEQ_GATE_MIN : g > SEQ_GATE_MAX ? SEQ_GATE_MAX : g;
                    out->seq_gate[b] = (uint8_t)g;
                    s = end;
                    while (isspace((unsigned char)*s)) s++;
                    bool have_dr = false;
                    if (*s == 'B' || *s == 'b') {                 /* optional DR: button notes */
                        s++;
                        have_dr = true;
                    } else if (isdigit((unsigned char)*s)) {      /* ... or a drum note */
                        long d = strtol(s, &end, 10);
                        if (d < SEQ_DRUM_MIN || d > SEQ_DRUM_MAX) {
                            snprintf(err, errlen, "line %d (B%d): DR must be B or %d-%d",
                                     line_no, b + 1, SEQ_DRUM_MIN, SEQ_DRUM_MAX);
                            return false;
                        }
                        out->seq_drum[b] = (uint8_t)d;
                        s = end;
                        have_dr = true;
                    }
                    while (isspace((unsigned char)*s)) s++;
                    if (have_dr && isdigit((unsigned char)*s)) {  /* optional [KIT] SVEL */
                        long n1 = strtol(s, &end, 10), n2 = -1;
                        s = end;
                        while (isspace((unsigned char)*s)) s++;
                        if (isdigit((unsigned char)*s)) {         /* two numbers: KIT SVEL */
                            n2 = strtol(s, &end, 10);
                            s = end;
                            while (isspace((unsigned char)*s)) s++;
                            if (seq_kit_index((int)n1) < 0) {
                                snprintf(err, errlen, "line %d (B%d): KIT must be 1, 2, 9, 17, 25, 26, 27, 33, 41, 49 or 57",
                                         line_no, b + 1);
                                return false;
                            }
                            out->seq_kit[b] = (uint8_t)n1;
                        }
                        long v = n2 >= 0 ? n2 : n1;               /* one number: SVEL (older files) */
                        if (v < 0 || v > 127) {
                            snprintf(err, errlen, "line %d (B%d): SVEL must be 0-127", line_no, b + 1);
                            return false;
                        }
                        out->seq_vel[b] = (uint8_t)v;
                    }
                }
            }
        }
        if (*s && *s != '#') {
            snprintf(err, errlen, "line %d (B%d): unexpected text after VEL (7 numbers, then optionally SEQ, A/H/T/O, G%%, DR, KIT and SVEL)",
                     line_no, b + 1);
            return false;
        }
        seen[b] = true;
        next = b + 1;
    }
    for (int b = 0; b < NUM_BUTTONS; b++) {
        if (!seen[b]) {
            snprintf(err, errlen, "button %d is missing", b + 1);
            return false;
        }
    }
    return true;
}

/* ---- Files (call with s_lock held) ---- */
static bool write_file(int slot, const char *text, size_t len)
{
    char path[32], tmp[32];
    slot_path(slot, path, sizeof(path));
    snprintf(tmp, sizeof(tmp), MOUNT "/slot%02d.tmp", slot + 1);
    FILE *f = fopen(tmp, "w");
    if (!f) {
        ESP_LOGE(TAG, "Can't write %s (errno %d: %s)", tmp, errno, strerror(errno));
        return false;
    }
    bool ok = fwrite(text, 1, len, f) == len;
    ok = (fclose(f) == 0) && ok;
    if (ok) {
        remove(path);                   /* FAT rename won't replace an existing file */
        ok = rename(tmp, path) == 0;
    }
    if (!ok) {
        ESP_LOGE(TAG, "Writing %s failed", path);
        remove(tmp);
    }
    return ok;
}

static bool write_preset(int slot, const preset_t *p)
{
    char *buf = malloc(PRESETS_TEXT_MAX);           /* heap: keep task stacks small */
    if (!buf) {
        return false;
    }
    size_t n = presets_format(slot, p, buf, PRESETS_TEXT_MAX);
    bool ok = write_file(slot, buf, n);
    free(buf);
    return ok;
}

static int read_file(int slot, char *buf, size_t len)
{
    char path[32];
    slot_path(slot, path, sizeof(path));
    FILE *f = fopen(path, "r");
    if (!f) {
        return -1;
    }
    size_t n = fread(buf, 1, len - 1, f);
    fclose(f);
    buf[n] = 0;
    return (int)n;
}

/* ---- Public API ---- */
void presets_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(nvs_open(NVS_NS, NVS_READWRITE, &s_nvs));

    const esp_vfs_fat_mount_config_t mcfg = {
        .format_if_mount_failed = true,     /* first start: create the file system */
        .max_files = 4,
        .allocation_unit_size = 4096,
    };
    static wl_handle_t wl;
    esp_err_t err = esp_vfs_fat_spiflash_mount_rw_wl(MOUNT, PART_LABEL, &mcfg, &wl);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Preset storage not available (%s) - using built-in presets", esp_err_to_name(err));
        return;
    }
    s_mounted = true;

    /* A storage area holding leftover data (e.g. from the board's factory
     * demo) can mount but refuse new files. If none of our files exist yet
     * and a test file can't be created, format it once. */
    struct stat st0;
    char first[32];
    slot_path(0, first, sizeof(first));
    if (stat(first, &st0) != 0) {
        FILE *t = fopen(MOUNT "/probe.tmp", "w");
        if (t) {
            fclose(t);
            remove(MOUNT "/probe.tmp");
        } else {
            ESP_LOGW(TAG, "Preset storage not writable (errno %d) - formatting it", errno);
            err = esp_vfs_fat_spiflash_format_rw_wl(MOUNT, PART_LABEL);
            if (err != ESP_OK) {
                ESP_LOGE(TAG, "Formatting failed (%s) - using built-in presets", esp_err_to_name(err));
                s_mounted = false;
                return;
            }
        }
    }

    uint64_t total = 0, free_b = 0;
    esp_vfs_fat_info(MOUNT, &total, &free_b);
    ESP_LOGI(TAG, "Preset storage mounted: %llu KB total, %llu KB free", total / 1024, free_b / 1024);

    /* Create any missing slot files: from edits saved in NVS by earlier
     * firmware (then drop those), otherwise from the factory data. */
    int created = 0, migrated = 0, titled = 0;
    for (int slot = 0; slot < NUM_SLOTS; slot++) {
        char path[32], key[16];
        struct stat st;
        slot_path(slot, path, sizeof(path));
        snprintf(key, sizeof(key), "slot%02d", slot + 1);
        if (stat(path, &st) == 0) {
            /* Files from before song titles: add the default title */
            char *buf = malloc(PRESETS_TEXT_MAX);
            preset_t p;
            char why[64];
            if (buf && read_file(slot, buf, PRESETS_TEXT_MAX) >= 0 &&
                presets_parse(buf, &p, why, sizeof(why)) && p.title[0] == 0) {
                default_title(slot, &p);
                if (write_preset(slot, &p)) {
                    titled++;
                }
            }
            free(buf);
            continue;
        }
        preset_t p;
        factory_preset(slot, &p);
        size_t len = sizeof(p.v);                   /* older firmware saved only the values */
        bool from_nvs = nvs_get_blob(s_nvs, key, p.v, &len) == ESP_OK && len == sizeof(p.v);
        if (!from_nvs) {
            factory_preset(slot, &p);
        }
        if (write_preset(slot, &p)) {
            created++;
            if (from_nvs) {
                nvs_erase_key(s_nvs, key);
                migrated++;
            }
        }
    }
    nvs_commit(s_nvs);
    ESP_LOGI(TAG, "Preset files in " MOUNT ": %d created (%d from saved edits), %d given a title",
             created, migrated, titled);
}

bool presets_load(int slot, preset_t *out, char *err, size_t errlen)
{
    bool ok = false;
    if (s_mounted) {
        char *buf = malloc(PRESETS_TEXT_MAX);
        if (buf) {
            xSemaphoreTake(s_lock, portMAX_DELAY);
            int n = read_file(slot, buf, PRESETS_TEXT_MAX);
            xSemaphoreGive(s_lock);
            if (n < 0) {
                snprintf(err, errlen, "slot%02d.txt missing", slot + 1);
            } else {
                char why[64];
                ok = presets_parse(buf, out, why, sizeof(why));
                if (ok && out->title[0] == 0) {
                    default_title(slot, out);       /* no TITLE line */
                }
                if (!ok) {
                    snprintf(err, errlen, "slot%02d.txt %s", slot + 1, why);
                }
            }
            free(buf);
        }
    } else {
        snprintf(err, errlen, "preset storage unavailable");
    }
    if (!ok) {
        ESP_LOGW(TAG, "Slot %d: %s - using built-in preset", slot + 1, err);
        factory_preset(slot, out);
    }
    return ok;
}

bool presets_save(int slot, const preset_t *p)
{
    if (!s_mounted) {
        return false;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool ok = write_preset(slot, p);
    xSemaphoreGive(s_lock);
    ESP_LOGI(TAG, "Slot %d %s", slot + 1, ok ? "saved" : "save FAILED");
    return ok;
}

int presets_read_text(int slot, char *buf, size_t len)
{
    if (!s_mounted) {
        return -1;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int n = read_file(slot, buf, len);
    xSemaphoreGive(s_lock);
    return n;
}

bool presets_write_text(int slot, const char *text, char *err, size_t errlen)
{
    preset_t p;
    if (!presets_parse(text, &p, err, errlen)) {
        return false;
    }
    if (!s_mounted) {
        snprintf(err, errlen, "preset storage unavailable");
        return false;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool ok = write_file(slot, text, strlen(text));   /* keep the user's text as written */
    xSemaphoreGive(s_lock);
    if (!ok) {
        snprintf(err, errlen, "writing the file failed");
        return false;
    }
    ESP_LOGI(TAG, "Slot %d replaced from the web page", slot + 1);
    if (s_on_changed) {
        s_on_changed(slot);
    }
    return true;
}

void presets_set_changed_cb(presets_changed_cb_t cb)
{
    s_on_changed = cb;
}

int presets_get_last_slot(void)
{
    uint8_t slot = 0;
    nvs_get_u8(s_nvs, "last_slot", &slot);
    return slot < NUM_SLOTS ? slot : 0;
}

void presets_set_last_slot(int slot)
{
    nvs_set_u8(s_nvs, "last_slot", (uint8_t)slot);
    nvs_commit(s_nvs);
}

_Static_assert(PATCH_EXTRA + sizeof(patch_array) / sizeof(patch_array[0]) - 1 == PATCH_MAX,
               "PATCH_MAX must match the number of entries in patch_array");

bool presets_patch_lookup(int patch, uint8_t *program, uint8_t *bank_msb)
{
    if (patch <= 0 || patch > PATCH_MAX) {
        return false;
    }
    if (patch < PATCH_EXTRA) {
        *program = patch - 1;                     /* patches are 1-based */
        *bank_msb = CONFIG_MIDI_DEFAULT_BANK_MSB;
    } else {
        const uint8_t *e = patch_array[patch - PATCH_EXTRA];
        *program = e[0];
        *bank_msb = e[1];
    }
    return true;
}

int presets_get_setting(const char *key, int def)
{
    uint8_t v;
    return nvs_get_u8(s_nvs, key, &v) == ESP_OK ? v : def;
}

void presets_set_setting(const char *key, int value)
{
    nvs_set_u8(s_nvs, key, (uint8_t)value);
    nvs_commit(s_nvs);
}
