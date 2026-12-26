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
        } else if (v < PATCH_EXTRA) {
            snprintf(out, len, "%d", v);
        } else {
            /* Extra-table patch: show the program number the original
               Arduino sketch would have sent (patch - 1), e.g. 170 -> 169 */
            snprintf(out, len, "%d", v - 1);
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
    display_fill_rect(58, 3, 12, 12, a->ble == BLE_MIDI_CONNECTED ? C_BLE_ON
                                    : a->ble == BLE_MIDI_CONNECTING ? C_WARN : C_BLE_OFF);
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
    if (a->view != VIEW_INFO) {
        const char *mode = a->edit ? "EDIT" : "NAV";
        /* 12x16 characters so it fits beside the battery */
        right = bx - 6 - (int)strlen(mode) * TCHAR_W;
        display_text_ex(right, 1, mode, TW_NUM, TW_DEN, 2, a->edit ? C_EDIT : C_TITLE);
    }
    /* Song title (or INFO) between the Bluetooth square and NAV/EDIT,
     * cut to the space available */
    const int tx0 = 76;
    int max_chars = (right - 6 - tx0) / TCHAR_W;
    snprintf(buf, sizeof(buf), "%s", a->view == VIEW_INFO ? "INFO" : a->preset.title);
    if (max_chars >= 0 && (int)strlen(buf) > max_chars) {
        buf[max_chars] = 0;
    }
    display_text_ex(tx0, 1, buf, TW_NUM, TW_DEN, 2, C_TITLE);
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
    const int dy = 11;

    snprintf(buf, sizeof(buf), "Firmware  v%s", esp_app_get_description()->version);
    display_text(2, y, buf, 1, C_TEXT); y += dy;
    snprintf(buf, sizeof(buf), "Song      %s", a->preset.title);
    display_text(2, y, buf, 1, C_TEXT); y += dy;
    static const char *const ble_txt[] = {"waiting", "connecting", "connected"};
    snprintf(buf, sizeof(buf), "BLE MIDI  \"%s\" %s", CONFIG_BLE_MIDI_NAME, ble_txt[a->ble]);
    display_text(2, y, buf, 1, a->midi_connected ? C_BLE_ON : C_TEXT); y += dy;
    snprintf(buf, sizeof(buf), "Wi-Fi     %s", s_snap.info);
    display_text(2, y, buf, 1, C_TEXT); y += dy;
    snprintf(buf, sizeof(buf), "Keyboard  %s", s_snap.kb);
    display_text(2, y, buf, 1, C_TEXT); y += dy;
    if (s_snap.status[0]) {
        display_text(2, y, s_snap.status, 1, C_WARN);
    }
    y += dy + 2;

    static const char *const help[] = {
        "Play 1-8   Spc l p 0   n j i 8",
        "Play 9-16  v g y 6     x d r 4",
        "Up/Down    Fn / Sym",
        "Left/Right w / 2   Edit on/off GPIO0",
        "Edit  w/2 -/+1  Fn/Sym +/-10 (oct)",
        "View h  Slot q/1  Notes a  Panic GPIO14",
        "Save to flash: hold GPIO14 5 s",
    };
    for (size_t i = 0; i < sizeof(help) / sizeof(help[0]); i++, y += dy) {
        display_text(2, y, help[i], 1, C_DIM);
    }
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
    case MSG_DISCARDED:        line1 = "Edits";      line2 = "discarded";       color = C_WARN;   break;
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

static void render(void)
{
    const app_state_t *a = &s_snap.app;
    display_fill(C_BG);
    render_header(a);
    if (a->view == VIEW_INFO) {
        render_info(a);
    } else {
        render_table(a);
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
