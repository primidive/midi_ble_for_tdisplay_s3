#include <math.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "nvs.h"
#include "battery.h"
#include "ui.h"
#include "user_config.h"

static const char *TAG = "battery";

#define PIN_BAT_ADC      4          /* GPIO4 = ADC1 channel 3 */
#define SAMPLE_MS        5000
#define AVG_SAMPLES      6          /* moving average over ~30 s on battery */
/* On USB the measured line sits at ~4.7-4.8 V (fed from USB), which a
 * LiPo (4.2 V max) can never reach - so this reliably means "USB in". */
#define USB_MV           4400
#define SETTLE_MS        60000      /* after unplugging, let the battery voltage settle */
#define TAPER_PCT        80.0f      /* above this the charger slows (constant-voltage phase) */
#define NVS_SAVE_STEP    5          /* save the last known level when it moves this much */

typedef enum { ST_BATTERY, ST_CHARGING, ST_SETTLING } bat_state_t;

/* Survives software restarts (OTA updates) and deep sleep, so a restart
 * while charging carries on with the estimate. Lost on power-off. */
#define RTC_MAGIC 0xBA77E22u
static RTC_NOINIT_ATTR struct {
    uint32_t magic;
    uint32_t state;
    float est;          /* estimated percent while charging / settling */
} s_rtc;

static adc_oneshot_unit_handle_t s_adc;
static adc_cali_handle_t s_cali;
static adc_channel_t s_chan;
static nvs_handle_t s_nvs;
static int s_saved_pct = -1;        /* last level written to flash */

/* Battery-line voltage in mV (average of 16 quick reads), or -1 on error */
static int read_mv(void)
{
    int sum = 0, n = 0;
    for (int i = 0; i < 16; i++) {
        int raw, mv;
        if (adc_oneshot_read(s_adc, s_chan, &raw) == ESP_OK &&
            adc_cali_raw_to_voltage(s_cali, raw, &mv) == ESP_OK) {
            sum += mv;
            n++;
        }
    }
    return n ? (sum / n) * 2 : -1;   /* x2: undo the resistor divider */
}

/* Typical single-cell LiPo discharge curve: voltage (mV) -> percent */
static int mv_to_percent(int mv)
{
    static const int tbl[][2] = {
        {4200, 100}, {4100, 90}, {4000, 80}, {3920, 70}, {3850, 60}, {3800, 50},
        {3750, 40},  {3700, 30}, {3650, 20}, {3550, 10}, {3450, 5},  {3300, 0},
    };
    const int n = sizeof(tbl) / sizeof(tbl[0]);
    if (mv >= tbl[0][0]) return 100;
    if (mv <= tbl[n - 1][0]) return 0;
    for (int i = 1; i < n; i++) {
        if (mv >= tbl[i][0]) {
            int v0 = tbl[i][0], p0 = tbl[i][1], v1 = tbl[i - 1][0], p1 = tbl[i - 1][1];
            return p0 + (mv - v0) * (p1 - p0) / (v1 - v0);
        }
    }
    return 0;
}

/* Percent added by charging for `ms` milliseconds, starting at `pct`.
 * Full rate up to 80 %, then half rate (the charger tapers off). */
static float charge_gain(float pct, int64_t ms)
{
    float per_ms = (float)USER_CHARGE_CURRENT_MA / USER_BATTERY_CAPACITY_MAH * 100.0f / 3600000.0f;
    if (pct >= TAPER_PCT) {
        per_ms *= 0.5f;
    }
    return per_ms * (float)ms;
}

/* Last known level, kept in flash so a start-up on USB has a starting point */
static int load_last_pct(void)
{
    uint8_t v = 0xFF;
    nvs_get_u8(s_nvs, "last_pct", &v);
    return v <= 100 ? v : -1;
}

static void save_last_pct(int pct)
{
    if (s_saved_pct < 0 || abs(pct - s_saved_pct) >= NVS_SAVE_STEP || (pct == 100 && s_saved_pct != 100)) {
        nvs_set_u8(s_nvs, "last_pct", (uint8_t)pct);
        nvs_commit(s_nvs);
        s_saved_pct = pct;
    }
}

static void battery_task(void *arg)
{
    int hist[AVG_SAMPLES];
    int count = 0, idx = 0;
    float est = 0;
    int64_t t_last = esp_timer_get_time() / 1000, t_settle = 0;
    bat_state_t st = ST_BATTERY;

    s_saved_pct = load_last_pct();

    /* Carry on a charge estimate from before a restart */
    esp_reset_reason_t rr = esp_reset_reason();
    if (s_rtc.magic == RTC_MAGIC && rr != ESP_RST_POWERON && rr != ESP_RST_BROWNOUT &&
        s_rtc.state != ST_BATTERY && s_rtc.est >= 0 && s_rtc.est <= 100) {
        st = (bat_state_t)s_rtc.state;
        est = s_rtc.est;
        t_settle = t_last;
        ESP_LOGI(TAG, "Continuing charge estimate from %.0f%%", est);
    }

    while (1) {
        int mv = read_mv();
        int64_t now = esp_timer_get_time() / 1000;
        int64_t dt = now - t_last;
        t_last = now;
        if (mv <= 0) {
            vTaskDelay(pdMS_TO_TICKS(SAMPLE_MS));
            continue;
        }
        bool usb = mv > USB_MV;

        switch (st) {
        case ST_BATTERY:
            if (usb) {
                /* USB plugged in: start from the level just before, or the
                 * last level saved (when we started up already on USB) */
                if (count) {
                    int sum = 0;
                    for (int i = 0; i < count; i++) sum += hist[i];
                    est = mv_to_percent(sum / count);
                } else {
                    est = s_saved_pct >= 0 ? s_saved_pct : 50;
                }
                st = ST_CHARGING;
                ESP_LOGI(TAG, "USB power detected (%d mV) - charging from about %.0f%%", mv, est);
            } else {
                hist[idx] = mv;
                idx = (idx + 1) % AVG_SAMPLES;
                if (count < AVG_SAMPLES) count++;
                int sum = 0;
                for (int i = 0; i < count; i++) sum += hist[i];
                int pct = mv_to_percent(sum / count);
                ui_set_battery(pct, false);
                save_last_pct(pct);
            }
            break;

        case ST_CHARGING:
            if (usb) {
                est += charge_gain(est, dt);
                if (est > 100) est = 100;
            } else {
                st = ST_SETTLING;            /* unplugged */
                t_settle = now;
                ESP_LOGI(TAG, "USB unplugged at about %.0f%% (%d mV)", est, mv);
            }
            break;

        case ST_SETTLING:
            if (usb) {
                st = ST_CHARGING;            /* plugged in again */
            } else if (now - t_settle >= SETTLE_MS) {
                st = ST_BATTERY;             /* back to reading the battery voltage */
                count = idx = 0;
            }
            break;
        }

        if (st == ST_BATTERY) {
            s_rtc.magic = 0;
        } else {
            int shown = (int)lroundf(est);
            ui_set_battery(shown, st == ST_CHARGING);
            save_last_pct(shown);
            s_rtc.state = st;
            s_rtc.est = est;
            s_rtc.magic = RTC_MAGIC;
        }
        ESP_LOGD(TAG, "%d mV state %d est %.1f", mv, st, est);
        vTaskDelay(pdMS_TO_TICKS(SAMPLE_MS));
    }
}

void battery_start(void)
{
    adc_unit_t unit;
    ESP_ERROR_CHECK(adc_oneshot_io_to_channel(PIN_BAT_ADC, &unit, &s_chan));
    adc_oneshot_unit_init_cfg_t ucfg = {.unit_id = unit};
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&ucfg, &s_adc));
    adc_oneshot_chan_cfg_t ccfg = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
    ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc, s_chan, &ccfg));
    adc_cali_curve_fitting_config_t cal = {
        .unit_id = unit, .chan = s_chan, .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ESP_ERROR_CHECK(adc_cali_create_scheme_curve_fitting(&cal, &s_cali));
    ESP_ERROR_CHECK(nvs_open("battery", NVS_READWRITE, &s_nvs));
    ESP_LOGI(TAG, "Battery %d mAh, charge current %d mA, voltage at start %d mV",
             USER_BATTERY_CAPACITY_MAH, USER_CHARGE_CURRENT_MA, read_mv());
    xTaskCreate(battery_task, "battery", 3072, NULL, 1, NULL);
}
