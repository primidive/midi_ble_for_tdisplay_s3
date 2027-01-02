#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_app_desc.h"
#include "app.h"
#include "display.h"
#include "ui.h"
#include "user_config.h"
#include "wifi.h"

#define C_BG        DISPLAY_RGB(0, 0, 0)
#define C_TEXT      DISPLAY_RGB(0, 230, 0)        /* green, like the original */
#define C_DIM       DISPLAY_RGB(120, 120, 140)
#define C_WHITE     DISPLAY_RGB(255, 255, 255)
#define C_TITLE     DISPLAY_RGB(100, 220, 255)
#define C_NAV       DISPLAY_RGB(30, 60, 220)      /* selection, navigate mode */
#define C_EDIT      DISPLAY_RGB(220, 30, 30)      /* selection, edit mode */
#define C_HELD      DISPLAY_RGB(255, 210, 0)      /* button being played */
#define C_BLE_ON    DISPLAY_RGB(0, 200, 255)
#define C_BLE_OFF   DISPLAY_RGB(60, 60, 60)
#define C_WARN      DISPLAY_RGB(255, 210, 80)
#define C_ORANGE    DISPLAY_RGB(255, 130, 0)      /* sync leader (L) */
#define C_SEQ_OFF   DISPLAY_RGB(255, 100, 100)    /* sequencer mode O (off) */

#define LINE_LEN    41
#define ROWS        8
#define ROW_Y0      30
#define ROW_H       17

static SemaphoreHandle_t s_lock;
static char s_info[LINE_LEN] = "Wi-Fi starting";
static char s_status[LINE_LEN];
static char s_kb[LINE_LEN] = "not started";
static int s_progress = -1;
static int s_battery = -1;
static bool s_charging;
static char s_msg1[24], s_msg2[24];
static TaskHandle_t s_task;

/* Everything the screen shows, copied under the lock and then drawn without
 * holding it - so key handling never waits for the (~13 ms) screen update. */
static struct {
    app_state_t app;
    char info[LINE_LEN];
    char status[LINE_LEN];
    char kb[LINE_LEN];
    int progress;
    int battery;
    bool charging;
    char msg1[24], msg2[24];
} s_snap;

/* Table text: 12x16-pixel characters (8x8 font scaled 1.5 wide, 2 tall) */
#define TW_NUM      3
#define TW_DEN      2
#define TCHAR_W     12
#define T_TEXT(x, y, s, color)  display_text_ex((x), (y), (s), TW_NUM, TW_DEN, 2, (color))

/* Column x positions and widths (in characters); 6 px gaps between columns.
 *   #   N1  N2  N3  N4  PAT  CH  VEL                                      */
#define BTN_X       0
#define BTN_CHARS   2
static const int COL_X[7]     = {30, 72, 114, 156, 198, 252, 282};
static const int COL_CHARS[7] = { 3,  3,   3,   3,   4,   2,   3};
static const char *const COL_T[7] = {"N1", "N2", "N3", "N4", "PAT", "CH", "VEL"};

static void format_cell(const app_state_t *a, int param, int b, char *out, size_t len)
{
    static const char *const sharps[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    static const char *const flats[12]  = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
    int v = a->preset.v[param][b];
    switch (param) {
    case P_PATCH:
        if (v == 0) {
            snprintf(out, len, "--");
        } else {
            snprintf(out, len, "%d", v);    /* same number as in the slot files */
        }
        break;
    case P_CHANNEL:
    case P_VOL:
        snprintf(out, len, "%d", v);
        break;
    default:
        if (v < NOTE_MIN) {
            snprintf(out, len, "--");
        } else if (a->note_fmt != NOTE_FMT_NUMBER) {
            const char *const *names = a->note_fmt == NOTE_FMT_FLAT ? flats : sharps;
            snprintf(out, len, "%s%d", names[v % 12], v / 12 - 1);   /* 60 = C4 */
        } else {
            snprintf(out, len, "%d", v);
        }
        break;
    }
}

static void render_header(const app_state_t *a)
{
    char buf[32];
    snprintf(buf, sizeof(buf), "S%02d", a->slot + 1);
    display_text(2, 1, buf, 2, C_WHITE);
    if (a->dirty) {
        display_text(50, 1, "*", 1, C_WARN);
    }
    if (a->usb_connected) {                          /* MIDI going over USB: green "U" */
        display_fill_rect(58, 3, 12, 12, C_TEXT);
        display_text(60, 5, "U", 1, C_BG);
    } else {
        display_fill_rect(58, 3, 12, 12, a->ble == BLE_MIDI_CONNECTED ? C_BLE_ON
                                        : a->ble == BLE_MIDI_CONNECTING ? C_WARN : C_BLE_OFF);
        if (a->usb_midi) {                           /* USB MIDI on, no computer yet */
            display_text(60, 5, "U", 1, C_BG);
        }
    }
    /* Battery, top-right corner: a vertical battery icon filled like a
     * water level, or with a lightning bolt while charging, followed by
     * the percentage (an estimate while charging). */
    int bx = DISPLAY_W;
    if (s_snap.battery >= 0) {
        static const char *const bolt[] = {      /* 6 x 10 */
            "....##", "...##.", "..##..", ".##...", "######",
            "...##.", "..##..", ".##...", "##....", "#.....",
        };
        const int bw = 10, bh = 14, by = 3, nub_w = 4, nub_h = 2;
        const int iw = bw - 4, ih = bh - 4;          /* inside, 1 px gap from the outline */
        int pct = s_snap.battery > 100 ? 100 : s_snap.battery;
        uint16_t level_c = pct > 50 ? C_TEXT : pct > 20 ? C_WARN : C_EDIT;

        snprintf(buf, sizeof(buf), "%d%%", pct);
        int tw = (int)strlen(buf) * 8;
        int tx = DISPLAY_W - 1 - tw;
        display_text(tx, by + (bh - 8) / 2, buf, 1, s_snap.charging ? C_TITLE : level_c);

        bx = tx - 4 - bw;
        display_fill_rect(bx + (bw - nub_w) / 2, by - nub_h, nub_w, nub_h, C_WHITE);   /* terminal */
        display_fill_rect(bx, by, bw, 1, C_WHITE);                                     /* outline */
        display_fill_rect(bx, by + bh - 1, bw, 1, C_WHITE);
        display_fill_rect(bx, by, 1, bh, C_WHITE);
        display_fill_rect(bx + bw - 1, by, 1, bh, C_WHITE);
        if (s_snap.charging) {
            for (int r = 0; r < ih; r++) {
                for (int col = 0; col < iw; col++) {
                    if (bolt[r][col] == '#') {
                        display_fill_rect(bx + 2 + col, by + 2 + r, 1, 1, C_HELD);
                    }
                }
            }
        } else {
            int lh = (pct * ih + 50) / 100;
            if (pct > 0 && lh == 0) lh = 1;          /* never look empty while above 0 % */
            display_fill_rect(bx + 2, by + 2 + ih - lh, iw, lh, level_c);
        }
    }
    int right = bx;                                  /* free space ends here */
    if (a->view != VIEW_INFO || a->perf) {
        char mode[12];
        uint16_t mode_c = a->edit ? C_EDIT : C_TITLE;
        if (a->perf) {                               /* performance mode and its pitch */
            snprintf(mode, sizeof(mode), "PERF");
            mode_c = a->edit ? C_EDIT : C_HELD;      /* red while the pitch is being edited */
        } else {
            snprintf(mode, sizeof(mode), "%s", a->edit ? "EDIT" : "NAV");
        }
        /* 12x16 characters so it fits beside the battery */
        right = bx - 6 - (int)strlen(mode) * TCHAR_W;
        display_text_ex(right, 1, mode, TW_NUM, TW_DEN, 2, mode_c);
    }
    /* Song title (or INFO) between the Bluetooth square and NAV/EDIT,
     * cut to the space available */
    int tx0 = 76;
    if (a->sync_mode != SYNC_OFF) {                  /* sync: L = leader, F = follower */
        const bool f = a->sync_mode == SYNC_FOLLOWER;
        uint16_t c = !f ? C_ORANGE : a->sync_leader ? C_TEXT : C_WARN;  /* F: green = leader heard */
        display_text_ex(tx0, 1, f ? "F" : "L", TW_NUM, TW_DEN, 2, c);
        tx0 += 2 * TCHAR_W + 2;                      /* the letter and a space */
    }
    if (a->seq_playing) {                            /* sequencer running: green play triangle */
        const int px = tx0 - 1, cy = 9;
        for (int i = 0; i < 10; i++) {
            int half = 6 - (i * 6) / 10;
            display_fill_rect(px + i, cy - half, 1, 2 * half, C_TEXT);
        }
        tx0 += 14;
    }
    int max_chars = (right - 6 - tx0) / TCHAR_W;
    uint16_t title_c = C_TITLE;
    if (a->view == VIEW_INFO) {
        snprintf(buf, sizeof(buf), "INFO");
    } else if (a->seq_mode || a->perf) {             /* sequencer / performance: tempo and repeat 1-4 */
        int bpm = (a->sync_mode == SYNC_FOLLOWER && a->sync_leader) ? a->sync_bpm : a->preset.bpm;
        snprintf(buf, sizeof(buf), "%dBPM %d/4", bpm, a->seq_pass + 1);
        title_c = a->seq_playing ? C_TEXT : C_TITLE;     /* green while running */
    } else {
        snprintf(buf, sizeof(buf), "%s", a->preset.title);
    }
    if (max_chars >= 0 && (int)strlen(buf) > max_chars) {
        buf[max_chars] = 0;
    }
    display_text_ex(tx0, 1, buf, TW_NUM, TW_DEN, 2, title_c);
}

/* Sequencer view, two pages:
 *   page 1: the 32 steps of each button (8x16 font, 8 px apart, a gap after
 *           every beat and a wider one between the bars), labelled by beat
 *   page 2: M (A/H/T/O), G% (gate), DR (B or drum note), KIT (drum kit; grey
 *           when DR is B) and VEL in the table font
 * While it plays, the first column of the beat being played lights up. */
#define C_BEAT      DISPLAY_RGB(120, 95, 0)
#define STEP_W      8
static bool seq_is_step(int col) { return col < NUM_STEPS; }

static int seq_col_width(int col)                    /* pixels */
{
    switch (col) {
    case SEQ_COL_MODE: return TCHAR_W;
    case SEQ_COL_GATE: return 2 * TCHAR_W;
    case SEQ_COL_DRUM: return 2 * TCHAR_W;
    case SEQ_COL_KIT:  return 2 * TCHAR_W;
    case SEQ_COL_VEL:  return 3 * TCHAR_W;
    default:           return STEP_W;                /* a step */
    }
}

static int seq_col_x(int col)
{
    switch (col) {
    case SEQ_COL_MODE: return 58;
    case SEQ_COL_GATE: return 104;
    case SEQ_COL_DRUM: return 154;
    case SEQ_COL_KIT:  return 204;
    case SEQ_COL_VEL:  return 258;
    default:           return 26 + col * STEP_W + (col / 4) * 4 + (col / 16) * 4;
    }
}

static void render_seq(const app_state_t *a)
{
    const int page = a->sel_row / ROWS;
    const bool steps_page = seq_is_step(a->seq_col);
    char buf[8];

    display_text(BTN_X + 1 + (BTN_CHARS * TCHAR_W - 8) / 2, 20, "#", 1, C_DIM);
    if (steps_page) {
        if (a->seq_playing && a->seq_beat >= 0) {
            int x = seq_col_x(a->seq_beat * 4);
            display_fill_rect(x - 1, 18, STEP_W + 2, ROW_Y0 + ROWS * ROW_H - 18, C_BEAT);
        }
        for (int i = 0; i < NUM_STEPS / 4; i++) {        /* beats 1-4 of each bar */
            char t[2] = {(char)('1' + i % 4), 0};
            display_text(seq_col_x(i * 4), 20, t, 1,
                         a->seq_playing && a->seq_beat == i ? C_WHITE : C_DIM);
        }
    } else {
        display_text(seq_col_x(SEQ_COL_MODE) + (TCHAR_W - 8) / 2, 20, "M", 1, C_DIM);
        display_text(seq_col_x(SEQ_COL_GATE) + (2 * TCHAR_W - 16) / 2, 20, "G%", 1, C_DIM);
        display_text(seq_col_x(SEQ_COL_DRUM) + (2 * TCHAR_W - 16) / 2, 20, "DR", 1, C_DIM);
        display_text(seq_col_x(SEQ_COL_KIT) + (2 * TCHAR_W - 24) / 2, 20, "KIT", 1, C_DIM);
        display_text(seq_col_x(SEQ_COL_VEL) + (3 * TCHAR_W - 24) / 2, 20, "VEL", 1, C_DIM);
    }

    for (int r = 0; r < ROWS; r++) {
        const int b = page * ROWS + r;
        const int y = ROW_Y0 + r * ROW_H;

        char num[12];
        snprintf(num, sizeof(num), "%2d", b + 1);
        if (a->held & (1u << b)) {
            display_fill_rect(BTN_X, y - 1, BTN_CHARS * TCHAR_W + 2, ROW_H, C_HELD);
            T_TEXT(BTN_X + 1, y, num, C_BG);
        } else {
            /* a toggle (T) button that is switched on: green number */
            bool tog_on = (a->preset.seq_toggle & a->seq_on) & (1u << b);
            T_TEXT(BTN_X + 1, y, num, tog_on ? C_TEXT : C_DIM);
        }

        const int c0 = steps_page ? 0 : NUM_STEPS, c1 = steps_page ? NUM_STEPS : SEQ_COLS;
        for (int c = c0; c < c1; c++) {
            uint16_t color;
            if (c < NUM_STEPS) {
                uint8_t v = a->preset.seq[b][c];
                buf[0] = seq_step_char(v);
                color = (v & SEQ_HEX) ? ((v & SEQ_PASS_MASK) ? C_TITLE : C_DIM)
                                      : ((v & SEQ_PASS_MASK) ? C_TEXT : C_DIM);
                buf[1] = 0;
            } else if (c == SEQ_COL_MODE) {
                bool aut = a->preset.seq_auto & (1u << b);
                bool tog = a->preset.seq_toggle & (1u << b);
                bool off = a->preset.seq_off & (1u << b);
                buf[0] = off ? 'O' : tog ? 'T' : aut ? 'A' : 'H';
                buf[1] = 0;
                color = off ? C_SEQ_OFF
                            : tog ? ((a->seq_on & (1u << b)) ? C_TEXT : C_DIM)   /* T: on (green) / off */
                            : aut ? C_TITLE : C_WARN;
            } else if (c == SEQ_COL_GATE) {
                snprintf(buf, sizeof(buf), "%2d", a->preset.seq_gate[b]);   /* 5-95, right-justified */
                color = C_TEXT;
            } else if (c == SEQ_COL_KIT) {
                snprintf(buf, sizeof(buf), "%2d", a->preset.seq_kit[b]);    /* grey: DR is B, no effect */
                color = a->preset.seq_drum[b] ? C_TEXT : C_DIM;
            } else if (c == SEQ_COL_VEL) {
                snprintf(buf, sizeof(buf), "%3d", a->preset.seq_vel[b]);    /* right-justified */
                color = a->preset.seq_vel[b] ? C_TEXT : C_DIM;
            } else if (a->preset.seq_drum[b]) {
                snprintf(buf, sizeof(buf), "%2d", a->preset.seq_drum[b]);   /* drum note */
                color = C_HELD;
            } else {
                snprintf(buf, sizeof(buf), " B");                          /* button notes */
                color = C_DIM;
            }
            const int x = seq_col_x(c), w = seq_col_width(c);
            const int pad = seq_is_step(c) ? 1 : 2;
            if (b == a->sel_row && c == a->seq_col) {
                display_fill_rect(x - pad, y - 1, w + 2 * pad, ROW_H, a->edit ? C_EDIT : C_NAV);
                color = C_WHITE;
            }
            if (seq_is_step(c)) {
                display_text_ex(x, y, buf, 1, 1, 2, color);    /* 8x16 */
            } else {
                T_TEXT(x, y, buf, color);
            }
        }
    }
}

static void render_table(const app_state_t *a)
{
    const int cols = app_view_cols(a->view);
    const int page = a->sel_row / ROWS;
    char buf[16];

    /* column titles (small font) */
    /* centred over each column (titles use the 8 px small font) */
    display_text(BTN_X + 1 + (BTN_CHARS * TCHAR_W - 8) / 2, 20, "#", 1, C_DIM);
    for (int c = 0; c < cols; c++) {
        int tw = (int)strlen(COL_T[c]) * 8;
        display_text(COL_X[c] + (COL_CHARS[c] * TCHAR_W - tw) / 2, 20, COL_T[c], 1, C_DIM);
    }

    for (int r = 0; r < ROWS; r++) {
        const int b = page * ROWS + r;
        const int y = ROW_Y0 + r * ROW_H;

        snprintf(buf, sizeof(buf), "%2d", b + 1);
        if (a->held & (1u << b)) {
            display_fill_rect(BTN_X, y - 1, BTN_CHARS * TCHAR_W + 2, ROW_H, C_HELD);
            T_TEXT(BTN_X + 1, y, buf, C_BG);
        } else {
            T_TEXT(BTN_X + 1, y, buf, C_DIM);
        }

        for (int c = 0; c < cols; c++) {
            const int param = app_col_param(a->view, c);
            format_cell(a, param, b, buf, sizeof(buf));
            /* every value is right-justified in its column */
            int pad = COL_CHARS[c] - (int)strlen(buf);
            int x = COL_X[c] + (pad < 0 ? 0 : pad * TCHAR_W);
            if (b == a->sel_row && c == a->sel_col[a->view]) {
                display_fill_rect(COL_X[c] - 2, y - 1, COL_CHARS[c] * TCHAR_W + 4, ROW_H,
                                  a->edit ? C_EDIT : C_NAV);
                T_TEXT(x, y, buf, C_WHITE);
            } else {
                T_TEXT(x, y, buf, C_TEXT);
            }
        }
    }
}

static void render_info(const app_state_t *a)
{
    char buf[64];
    int y = 24;
    /* 7 help lines + the status line + 7 or 8 info lines in the space below the header */
    const int lines = 7 + 1 + (a->usb_midi ? 8 : 7);
    int dy = (DISPLAY_H - y - 2) / lines;
    dy = dy > 11 ? 11 : dy;

    snprintf(buf, sizeof(buf), "Firmware  v%s", esp_app_get_description()->version);
    display_text(2, y, buf, 1, C_TEXT); y += dy;
    snprintf(buf, sizeof(buf), "Song      %s", a->preset.title);
    display_text(2, y, buf, 1, C_TEXT); y += dy;
    static const char *const ble_txt[] = {"waiting", "connecting", "connected"};
    snprintf(buf, sizeof(buf), "BLE MIDI  \"%s\" %s", wifi_ble_name(), ble_txt[a->ble]);
    display_text(2, y, buf, 1, a->midi_connected ? C_BLE_ON : C_TEXT); y += dy;
    if (a->usb_midi) {
        snprintf(buf, sizeof(buf), "USB MIDI  %s", a->usb_connected ? "connected (in use)" : "on, not connected");
        display_text(2, y, buf, 1, a->usb_connected ? C_TEXT : C_WARN); y += dy;
    }
    static const char *const sync_txt[] = {"off (Enter to change)", "leader", "follower"};
    if (a->sync_mode == SYNC_FOLLOWER) {
        snprintf(buf, sizeof(buf), "Sync      follower, %s", !a->sync_leader ? "no leader" :
                 a->sync_leader_playing ? (a->sync_joined ? "playing along" : "leader playing")
                                        : "leader stopped");
    } else {
        snprintf(buf, sizeof(buf), "Sync      %s", sync_txt[a->sync_mode]);
    }
    display_text(2, y, buf, 1, a->sync_mode == SYNC_FOLLOWER && !a->sync_leader ? C_WARN : C_TEXT);
    y += dy;
    snprintf(buf, sizeof(buf), "Wi-Fi     %s", s_snap.info);
    display_text(2, y, buf, 1, C_TEXT); y += dy;
    if (strncmp(s_snap.info, "IP ", 3) == 0) {          /* web preset editor at the board's mDNS name */
        char url[64];
        snprintf(url, sizeof(url), "%s.local/presets", wifi_hostname());
        const int x0 = 2 + 10 * 8, avail = DISPLAY_W - x0 - 1, len = (int)strlen(url);
        display_text(2, y, "Editor", 1, C_BLE_ON);
        if (len * 8 <= avail) {
            display_text(x0, y, url, 1, C_BLE_ON);
        } else {                                        /* long name: narrower letters */
            int cw = avail / len;
            display_text_ex(x0, y, url, cw < 5 ? 5 : cw, 8, 1, C_BLE_ON);
        }
    } else {
        display_text(2, y, "Editor    needs Wi-Fi", 1, C_DIM);
    }
    y += dy;
    snprintf(buf, sizeof(buf), "Keyboard  %s", s_snap.kb);
    display_text(2, y, buf, 1, C_TEXT); y += dy;
    if (s_snap.status[0]) {
        display_text(2, y, s_snap.status, 1, C_WARN);
    }
    y += dy + 2;

    static const char *const help[] = {
        "Play 1-8   Spc l p 0   n j i 8",
        "Play 9-16  v g y 6     x d r 4",
        "Move  Fn/Sym up/down  w/2 left/right",
        "Edit GPIO0  Fn/Sym +/-1  q/1 -/+10",
        "View Del Slot q/1 Notes a Panic GPIO14",
        "Save: hold GPIO14 5s Play Aa Wi-Fi GPIO0",
        "Seq: w/2 past VEL/N1 E+q/1 BPM Sync Ent",
    };
    for (size_t i = 0; i < sizeof(help) / sizeof(help[0]); i++, y += dy) {
        display_text(2, y, help[i], 1, C_DIM);
    }
}

/* Wi-Fi setup screen (see wset_t in app.h) */
static void render_wset(const app_state_t *a)
{
    const wset_t *w = &a->wset;
    char buf[80];
    const int x0 = 2, xv = 2 + 14 * 8, rh = 14;
    int y = 24;

    if (w->list) {                              /* network list */
        display_text(x0, y, w->scanning ? "Scanning for networks..." : "Choose a network", 1, C_TITLE);
        y += rh + 2;
        if (!w->scanning) {
            const int n = w->list_n + 1, vis = 7;
            int first = w->list_sel - vis + 1;
            first = first < 0 ? 0 : first;
            for (int i = first; i < n && i < first + vis; i++, y += rh) {
                const bool sel = i == w->list_sel;
                if (i == w->list_n) {
                    snprintf(buf, sizeof(buf), "(type a name)");
                } else {
                    const wifi_net_t *net = &w->nets[i];
                    const int bars = net->rssi > -55 ? 4 : net->rssi > -67 ? 3 : net->rssi > -78 ? 2 : 1;
                    snprintf(buf, sizeof(buf), "%-28.28s %.*s%s", net->ssid, bars, "||||",
                             net->open ? " open" : "");
                }
                if (sel) {
                    display_fill_rect(0, y - 3, DISPLAY_W, rh, C_NAV);
                }
                display_text(x0, y, buf, 1, sel ? C_WHITE : C_TEXT);
            }
        }
        display_text(x0, DISPLAY_H - 10,
                     DISPLAY_ARROW_UP "/" DISPLAY_ARROW_DOWN " Fn/Sym  Enter choose  Del back", 1, C_DIM);
        return;
    }

    snprintf(buf, sizeof(buf), "Wi-Fi setup   %s.local", wifi_hostname());
    display_text(x0, y, buf, 1, C_TITLE);
    y += rh + 2;

    static const char *const labels[WSET_ROWS] = {"Wi-Fi", "Network", "Password", "OTA password",
                                                  "Connect", "Forget Wi-Fi"};
    for (int r = 0; r < WSET_ROWS; r++, y += rh) {
        const bool sel = r == w->row, typing = w->typing == r;
        const char *src = typing ? w->buf : r == WSET_ROW_NET ? w->ssid
                        : r == WSET_ROW_PASS ? w->pass : r == WSET_ROW_OTA ? w->ota : NULL;
        uint16_t vc = C_TEXT;
        buf[0] = 0;
        if (r == WSET_ROW_WIFI) {
            const bool on = wifi_enabled();
            snprintf(buf, sizeof(buf), "%s", on ? "on" : "off (not searching)");
            vc = on ? C_TEXT : C_WARN;
        }
        if (src) {
            size_t len = strlen(src);
            if (r == WSET_ROW_NET) {
                snprintf(buf, sizeof(buf), "%s", len || typing ? src : "(none: press Enter)");
                vc = len || typing ? C_TEXT : C_WARN;
            } else if (len == 0 && !typing) {
                snprintf(buf, sizeof(buf), "%s", r == WSET_ROW_OTA && !w->ota_changed &&
                         !wifi_ota_password_saved() && wifi_ota_password()[0] ? "(built in)" : "(none)");
                vc = C_DIM;
            } else {                            /* passwords: * except the last one typed */
                size_t show = len > 24 ? 24 : len, i = 0;
                for (; i < show; i++) buf[i] = '*';
                if (typing && len) buf[show - 1] = src[len - 1];
                buf[show] = 0;
            }
            if (typing) {
                strlcat(buf, "_", sizeof(buf));
            }
        }
        if (sel) {
            display_fill_rect(0, y - 3, DISPLAY_W, rh, typing ? C_EDIT : C_NAV);
        }
        display_text(x0, y, labels[r], 1, sel ? C_WHITE : C_DIM);
        if (buf[0]) {
            display_text(xv, y, buf, 1, sel ? C_WHITE : vc);
        }
        if (typing) {                           /* keyboard layer, right-hand side */
            const char *layer = (w->sym_held || w->sym_once) ? "sym" : w->caps ? "ABC" : "abc";
            display_text(DISPLAY_W - 3 * 8 - 2, y, layer, 1, C_WARN);
        }
    }

    y += 4;
    snprintf(buf, sizeof(buf), "Wi-Fi %s", s_snap.info);
    display_text(x0, y, buf, 1, strncmp(s_snap.info, "IP ", 3) == 0 ? C_BLE_ON : C_TEXT);
    y += 11;
    if (w->note[0]) {
        display_text(x0, y, w->note, 1, C_WARN);
    } else if (s_snap.status[0]) {
        display_text(x0, y, s_snap.status, 1, C_WARN);
    }

    display_text(x0, DISPLAY_H - 10,
                 w->typing >= 0 ? "Del erase Enter OK GPIO0 cancel Aa Sym"
                                : DISPLAY_ARROW_UP "/" DISPLAY_ARROW_DOWN " Fn/Sym  Enter select  Del back",
                 1, C_DIM);
}

static void render_progress(void)
{
    const int w = 260, h = 60, x = (DISPLAY_W - w) / 2, y = (DISPLAY_H - h) / 2;
    display_fill_rect(x, y, w, h, C_DIM);
    display_fill_rect(x + 2, y + 2, w - 4, h - 4, C_BG);
    display_text_centered(y + 10, s_snap.status, 2, C_WHITE);
    display_fill_rect(x + 10, y + 36, w - 20, 14, C_DIM);
    display_fill_rect(x + 12, y + 38, w - 24, 10, C_BG);
    display_fill_rect(x + 12, y + 38, (w - 24) * s_snap.progress / 100, 10, DISPLAY_RGB(80, 220, 100));
}

/* Bluetooth pop-up box in the middle of the screen */
static void render_ble_msg(const app_state_t *a)
{
    const char *line1 = "Bluetooth", *line2;
    uint16_t color;
    switch (a->ble_msg) {
    case BLE_MSG_CONNECTING:   line2 = "connecting...";  color = C_WARN;   break;
    case BLE_MSG_CONNECTED:    line2 = "connected";      color = C_BLE_ON; break;
    case BLE_MSG_DISCONNECTED: line2 = "disconnected";   color = C_DIM;    break;
    case MSG_SAVED:            line1 = "Saved";      line2 = "to flash";        color = C_BLE_ON; break;
    case MSG_SAVE_FAILED:      line1 = "Save";       line2 = "FAILED";          color = C_EDIT;   break;
    case MSG_NOTHING_TO_SAVE:  line1 = "Nothing";    line2 = "to save";         color = C_DIM;    break;
    case MSG_USB_MIDI:         line1 = "USB MIDI";   line2 = "on";              color = C_TEXT;   break;
    case MSG_SYNC_OFF:         line1 = "Sync";       line2 = "off";             color = C_DIM;    break;
    case MSG_SYNC_LEADER:      line1 = "Sync";       line2 = "leader";          color = C_TITLE;  break;
    case MSG_SYNC_FOLLOWER:    line1 = "Sync";       line2 = "follower";        color = C_TEXT;   break;
    case MSG_DISCARDED:        line1 = "Edits";      line2 = "discarded";       color = C_WARN;   break;
    case MSG_PERF_ON:          line1 = "Performance"; line2 = "mode";           color = C_HELD;   break;
    case MSG_PERF_OFF:         line1 = "Normal";     line2 = "mode";            color = C_TITLE;  break;
    default: return;
    }
    const int w = 240, h = 62, x = (DISPLAY_W - w) / 2, y = (DISPLAY_H - h) / 2;
    display_fill_rect(x, y, w, h, color);
    display_fill_rect(x + 3, y + 3, w - 6, h - 6, C_BG);
    display_text_centered(y + 12, line1, 2, C_WHITE);
    display_text_centered(y + 34, line2, 2, color);
}

static void take_snapshot(void)
{
    ui_lock();
    s_snap.app = *app_state();
    memcpy(s_snap.info, s_info, LINE_LEN);
    memcpy(s_snap.status, s_status, LINE_LEN);
    memcpy(s_snap.kb, s_kb, LINE_LEN);
    s_snap.progress = s_progress;
    s_snap.battery = s_battery;
    s_snap.charging = s_charging;
    memcpy(s_snap.msg1, s_msg1, sizeof(s_msg1));
    memcpy(s_snap.msg2, s_msg2, sizeof(s_msg2));
    ui_unlock();
}

/* A frame of 2 px lines */
static void frame(int x, int y, int w, int h, uint16_t c)
{
    display_fill_rect(x, y, w, 2, c);
    display_fill_rect(x, y + h - 2, w, 2, c);
    display_fill_rect(x, y, 2, h, c);
    display_fill_rect(x + w - 2, y, 2, h, c);
}

/* Performance mode, below the header: the pitch on the left and a 4x4 grid
 * of the buttons on the right (1-4 bottom row ... 13-16 top row), showing
 * the A/H/T/O mode of each button with steps. Only the pitch can be edited
 * (GPIO0): then it has a red frame and up / down change it. */
static void render_perf(const app_state_t *a)
{
    char buf[8];

    const int pw = 168;                              /* left part: name, pitch, beats */

    /* song name: 8x16 characters (21 per line), up to 2 lines, broken at a
     * space where possible */
    {
        const int per_line = pw / 8;
        const char *t = a->preset.title;
        int len = (int)strlen(t);
        for (int line = 0, y = 24; line < 2 && len > 0; line++, y += 18) {
            int n = len;
            if (n > per_line) {
                n = per_line;
                if (line == 0) {
                    for (int k = per_line; k > per_line / 2; k--) {
                        if (t[k] == ' ') {
                            n = k;                   /* break at the last space */
                            break;
                        }
                    }
                }
            }
            char ln[24];
            snprintf(ln, sizeof(ln), "%.*s", n, t);
            display_text_ex((pw - n * 8) / 2, y, ln, 1, 1, 2, C_TITLE);
            t += n;
            len -= n;
            while (*t == ' ') {
                t++;
                len--;
            }
        }
    }

    /* pitch: small label, 3x digits (24 px) */
    display_text((pw - 5 * 8) / 2, 66, "PITCH", 1, C_DIM);
    snprintf(buf, sizeof(buf), a->pitch ? "%+d" : "0", a->pitch);
    display_text((pw - (int)strlen(buf) * 24) / 2, 80, buf, 3, a->pitch ? C_HELD : C_WHITE);
    if (a->edit) {
        frame((pw - 88) / 2, 76, 88, 32, C_EDIT);
    }

    /* beats 1 2 3 4 1 2 3 4 (2 bars) as squares under the pitch; the beat
     * being played is lit while the sequencer runs */
    const int bw = 18, bh = 18, bgap = 2, bar_gap = 6, by = 118;
    int bx = (pw - (8 * bw + 6 * bgap + bar_gap)) / 2;
    for (int i = 0; i < 8; i++) {
        const bool lit = a->seq_playing && a->seq_beat == i;
        char d[2] = {(char)('1' + i % 4), 0};
        display_fill_rect(bx, by, bw, bh, lit ? C_TEXT : DISPLAY_RGB(25, 25, 35));
        display_text(bx + (bw - 16) / 2 + 1, by + (bh - 16) / 2, d, 2, lit ? C_BG : C_DIM);
        bx += bw + (i == 3 ? bar_gap : bgap);
    }

    /* grid */
    const int sq = 29, gap = 3, gx = DISPLAY_W - 4 * sq - 3 * gap - 10, gy = 24;
    for (int b = 0; b < NUM_BUTTONS; b++) {
        const int row = 3 - b / 4, col = b % 4;      /* row 0 = top = buttons 13-16 */
        const int x = gx + col * (sq + gap), y = gy + row * (sq + gap);
        const uint16_t bit = 1u << b;
        bool steps = false;
        for (int i = 0; i < NUM_STEPS && !steps; i++) {
            steps = a->preset.seq[b][i] & SEQ_PASS_MASK;
        }
        display_fill_rect(x, y, sq, sq, (a->held & bit) ? C_BLE_OFF : DISPLAY_RGB(25, 25, 35));
        if (steps) {
            bool tog = a->preset.seq_toggle & bit, aut = a->preset.seq_auto & bit;
            bool off = a->preset.seq_off & bit;
            char m[2] = {off ? 'O' : tog ? 'T' : aut ? 'A' : 'H', 0};
            uint16_t c = off ? C_SEQ_OFF : tog ? ((a->seq_on & bit) ? C_TEXT : C_DIM) : aut ? C_TITLE : C_WARN;
            display_text(x + (sq - 16) / 2, y + (sq - 16) / 2, m, 2, c);
        }
    }

    display_text_centered(DISPLAY_H - 12,
                          a->edit ? DISPLAY_ARROW_UP "/" DISPLAY_ARROW_DOWN " pitch  " DISPLAY_ARROW_LEFT "/" DISPLAY_ARROW_RIGHT " BPM  #: undo  E: done"
                                  : "E: edit pitch   </> slot   hold #: exit",
                          1, C_DIM);
}

/* "Edits will be discarded" dialog with Cancel / Continue */
static void render_confirm(const app_state_t *a)
{
    const int w = 260, h = 104, x = (DISPLAY_W - w) / 2, y = (DISPLAY_H - h) / 2;
    display_fill_rect(x, y, w, h, C_WARN);
    display_fill_rect(x + 3, y + 3, w - 6, h - 6, C_BG);
    static const char l1[] = "Edits will be discarded", l2[] = "Press # to confirm";
    display_text_ex((DISPLAY_W - (int)strlen(l1) * 8) / 2, y + 10, l1, 1, 1, 2, C_WARN);
    display_text_ex((DISPLAY_W - (int)strlen(l2) * 8) / 2, y + 32, l2, 1, 1, 2, C_DIM);
    static const char *const names[2] = {"Cancel", "Continue"};
    const int bw = 100, bh = 28, gap = 20, by = y + h - bh - 12;
    for (int i = 0; i < 2; i++) {
        const int bx = (DISPLAY_W - 2 * bw - gap) / 2 + i * (bw + gap);
        const bool sel = a->confirm_sel == i;
        if (sel) {
            display_fill_rect(bx, by, bw, bh, C_NAV);
        } else {
            frame(bx, by, bw, bh, C_DIM);
        }
        display_text_ex(bx + (bw - (int)strlen(names[i]) * 8) / 2, by + (bh - 16) / 2,
                        names[i], 1, 1, 2, sel ? C_WHITE : C_DIM);
    }
}

static void render(void)
{
    const app_state_t *a = &s_snap.app;
    display_fill(C_BG);
    render_header(a);
    if (a->perf) {
        render_perf(a);
    } else if (a->view == VIEW_INFO && a->wset.on) {
        render_wset(a);
    } else if (a->view == VIEW_INFO) {
        render_info(a);
    } else {
        if (a->seq_mode) {
            render_seq(a);
        } else {
            render_table(a);
        }
    }
    if (s_snap.msg1[0]) {
        const int w = 280, h = 62, x = (DISPLAY_W - w) / 2, y = (DISPLAY_H - h) / 2;
        display_fill_rect(x, y, w, h, C_TITLE);
        display_fill_rect(x + 3, y + 3, w - 6, h - 6, C_BG);
        display_text_centered(y + 12, s_snap.msg1, 2, C_WHITE);
        display_text_centered(y + 38, s_snap.msg2, 1, C_TITLE);
    } else if (s_snap.progress >= 0) {
        render_progress();
    } else {
        render_ble_msg(a);
    }
    if (a->confirm) {
        render_confirm(a);                           /* on top of everything */
    }
    display_flush();
}

/* Low-priority task: sleeps until a redraw is requested. Requests made while
 * a frame is being drawn are merged into one more redraw. */
static void display_task(void *arg)
{
    while (1) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        take_snapshot();
        render();
    }
}

void ui_init(void)
{
    s_lock = xSemaphoreCreateRecursiveMutex();
    display_init();
    take_snapshot();
    render();                       /* first frame before the backlight comes on */
    display_backlight(1);
    xTaskCreate(display_task, "display", 4096, NULL, 2, &s_task);
}

void ui_lock(void)   { xSemaphoreTakeRecursive(s_lock, portMAX_DELAY); }
void ui_unlock(void) { xSemaphoreGiveRecursive(s_lock); }

void ui_redraw(void)
{
    if (s_task) {
        xTaskNotifyGive(s_task);
    }
}

/* Update a status string; request a redraw only if the text changed and is
 * currently visible. */
static void set_line(char *dst, bool info_only, const char *fmt, va_list ap)
{
    char tmp[LINE_LEN];
    vsnprintf(tmp, sizeof(tmp), fmt, ap);
    ui_lock();
    bool changed = strcmp(dst, tmp) != 0;
    if (changed) {
        strcpy(dst, tmp);
    }
    bool visible = app_state()->view == VIEW_INFO || (!info_only && s_progress >= 0);
    ui_unlock();
    if (changed && visible) {
        ui_redraw();
    }
}

void ui_set_info(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    set_line(s_info, true, fmt, ap);
    va_end(ap);
}

void ui_set_status(const char *fmt, ...)       /* also shown in the OTA overlay */
{
    va_list ap;
    va_start(ap, fmt);
    set_line(s_status, false, fmt, ap);
    va_end(ap);
}

void ui_show_message(const char *line1, const char *line2)
{
    ui_lock();
    strlcpy(s_msg1, line1 ? line1 : "", sizeof(s_msg1));
    strlcpy(s_msg2, line2 ? line2 : "", sizeof(s_msg2));
    ui_unlock();
    ui_redraw();
}

void ui_set_battery(int percent, bool charging)
{
    ui_lock();
    bool changed = (s_battery != percent || s_charging != charging);
    s_battery = percent;
    s_charging = charging;
    ui_unlock();
    if (changed) {
        ui_redraw();
    }
}

void ui_set_keyboard(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    set_line(s_kb, true, fmt, ap);
    va_end(ap);
}

void ui_set_progress(int percent)
{
    percent = percent > 100 ? 100 : percent;
    ui_lock();
    bool changed = s_progress != percent;
    s_progress = percent;
    ui_unlock();
    if (changed) {
        ui_redraw();
    }
}
