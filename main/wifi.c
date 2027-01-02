#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "mdns.h"
#include "nvs.h"
#include "ui.h"
#include "wifi.h"
#include "user_config.h"

static const char *TAG = "wifi";
#define CONNECTED_BIT BIT0
#define NVS_NS        "wifi"

static EventGroupHandle_t s_events;
static esp_timer_handle_t s_retry_timer;
static SemaphoreHandle_t s_lock;            /* guards the scan results */
static wifi_started_cb_t s_on_started;
static int s_failures;
static bool s_radio_up;                     /* esp_wifi_start done */
static volatile bool s_connected;
static volatile bool s_scanning;            /* no reconnect attempts while scanning */
static volatile bool s_own_leave;           /* the next "leaving" disconnect is ours */
static void (*s_scan_done)(void);

static char s_ssid[33], s_pass[65], s_ota[65];
static bool s_ota_saved;
static bool s_off;                          /* Wi-Fi switched off on the setup screen */
static uint8_t s_home_chan;                 /* the network's channel when last joined (0 = unknown) */

#define SCAN_MAX 12
static wifi_net_t s_nets[SCAN_MAX];
static int s_num_nets;

/* Retry quickly at first, then every 30 s so a missing network doesn't keep
 * the radio busy scanning (which would add Bluetooth MIDI latency). */
#define RETRY_FAST_MS   1000
#define RETRY_SLOW_MS   30000
#define FAST_RETRIES    5

/* ---- saved settings ---- */

static bool nvs_get(const char *key, char *out, size_t len)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        return false;
    }
    size_t n = len;
    bool ok = nvs_get_str(h, key, out, &n) == ESP_OK;
    nvs_close(h);
    return ok;
}

static void nvs_put(const char *key, const char *value)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) {
        return;
    }
    if (value) {
        nvs_set_str(h, key, value);
    } else {
        nvs_erase_key(h, key);
    }
    nvs_commit(h);
    nvs_close(h);
}

static uint8_t nvs_get_u8_or(const char *key, uint8_t def)
{
    nvs_handle_t h;
    uint8_t v = def;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        nvs_get_u8(h, key, &v);
        nvs_close(h);
    }
    return v;
}

static void nvs_put_u8(const char *key, uint8_t v)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u8(h, key, v);
        nvs_commit(h);
        nvs_close(h);
    }
}

static void load_settings(void)
{
    if (!nvs_get("ssid", s_ssid, sizeof(s_ssid)) || !s_ssid[0] ||
        !nvs_get("pass", s_pass, sizeof(s_pass))) {
        strlcpy(s_ssid, USER_WIFI_SSID, sizeof(s_ssid));          /* built in (or none) */
        strlcpy(s_pass, USER_WIFI_PASSWORD, sizeof(s_pass));
    }
    s_off = nvs_get_u8_or("off", 0) != 0;
    s_home_chan = nvs_get_u8_or("chan", 0);
    s_ota_saved = nvs_get("ota", s_ota, sizeof(s_ota));
    if (!s_ota_saved) {
        strlcpy(s_ota, CONFIG_OTA_PASSWORD, sizeof(s_ota));
    }
}

/* ---- names ---- */

static char s_ble_name[40], s_host[40];

static void make_names(void)
{
    if (s_host[0]) {
        return;
    }
#if CONFIG_DEVICE_NAME_MAC_SUFFIX
    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_BASE);
    snprintf(s_ble_name, sizeof(s_ble_name), "%s %02X%02X", CONFIG_BLE_MIDI_NAME, mac[4], mac[5]);
    snprintf(s_host, sizeof(s_host), "%s-%02x%02x", CONFIG_DEVICE_HOSTNAME, mac[4], mac[5]);
#else
    strlcpy(s_ble_name, CONFIG_BLE_MIDI_NAME, sizeof(s_ble_name));
    strlcpy(s_host, CONFIG_DEVICE_HOSTNAME, sizeof(s_host));
#endif
}

const char *wifi_ble_name(void) { make_names(); return s_ble_name; }
const char *wifi_hostname(void) { make_names(); return s_host; }

/* ---- connection ---- */

/* Join the saved network? (set up, and Wi-Fi not switched off) */
static bool want_join(void)
{
    return s_ssid[0] && !s_off;
}

/* The channel used while not on a network: the saved network's channel
 * when it was last joined (so boards set up on the same network still hear
 * each other when it's gone), else SYNC_CHANNEL */
static int park_chan(void)
{
    return s_ssid[0] && s_home_chan ? s_home_chan : SYNC_CHANNEL;
}

/* Not on a network: sit on that channel so ESP-NOW reaches the other
 * boards (fails harmlessly while a connection attempt is running) */
static void park_channel(void)
{
    if (!s_connected && !s_scanning) {
        esp_wifi_set_channel(park_chan(), WIFI_SECOND_CHAN_NONE);
    }
}

/* INFO line while not joining a network */
static void show_idle_info(void)
{
    if (s_off) {
        ui_set_info(s_radio_up ? "off (sync: channel %d)" : "off (GPIO0 to change)", park_chan());
    } else if (s_radio_up) {
        ui_set_info("not set up (sync: channel %d)", park_chan());
    } else {
        ui_set_info("not set up: press GPIO0");
    }
}

static void retry_connect(void *arg)
{
    if (want_join() && !s_scanning) {
        esp_wifi_connect();
    }
}

static void store_scan(void)
{
    uint16_t n = 0;
    esp_wifi_scan_get_ap_num(&n);
    wifi_ap_record_t *recs = n ? calloc(n, sizeof(*recs)) : NULL;
    if (!recs) {
        n = 0;
    }
    esp_wifi_scan_get_ap_records(&n, recs);     /* also frees the driver's list */

    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_num_nets = 0;
    for (int i = 0; i < n; i++) {
        const char *name = (const char *)recs[i].ssid;
        if (!name[0]) {
            continue;                           /* hidden network */
        }
        int j;
        for (j = 0; j < s_num_nets && strcmp(s_nets[j].ssid, name) != 0; j++) {
        }
        if (j < s_num_nets) {                   /* same name seen: keep the stronger */
            if (recs[i].rssi > s_nets[j].rssi) {
                s_nets[j].rssi = recs[i].rssi;
            }
            continue;
        }
        if (s_num_nets < SCAN_MAX) {
            wifi_net_t *w = &s_nets[s_num_nets++];
            strlcpy(w->ssid, name, sizeof(w->ssid));
            w->rssi = recs[i].rssi;
            w->open = recs[i].authmode == WIFI_AUTH_OPEN;
        }
    }
    for (int i = 1; i < s_num_nets; i++) {      /* strongest first */
        for (int j = i; j > 0 && s_nets[j].rssi > s_nets[j - 1].rssi; j--) {
            wifi_net_t t = s_nets[j];
            s_nets[j] = s_nets[j - 1];
            s_nets[j - 1] = t;
        }
    }
    xSemaphoreGive(s_lock);
    free(recs);
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (want_join()) {
            ui_set_info("Joining %s", s_ssid);
            esp_wifi_connect();
        } else {
            park_channel();
            show_idle_info();
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE) {
        store_scan();
        s_scanning = false;
        if (want_join() && !s_connected) {
            esp_wifi_connect();                 /* carry on joining */
        } else {
            park_channel();
        }
        if (s_scan_done) {
            s_scan_done();
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *ev = (wifi_event_sta_disconnected_t *)data;
        s_connected = false;
        xEventGroupClearBits(s_events, CONNECTED_BIT);
        if (s_own_leave && ev->reason == WIFI_REASON_ASSOC_LEAVE) {
            s_own_leave = false;                /* we disconnected on purpose */
            return;
        }
        if (!want_join() || s_scanning) {
            park_channel();
            return;                             /* off, forgotten or scanning: don't retry */
        }
        park_channel();                         /* sync works between attempts */
        const char *why;
        switch (ev->reason) {
        case WIFI_REASON_NO_AP_FOUND:
        case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
        case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
        case WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD:
            why = "network not found";
            break;
        case WIFI_REASON_AUTH_FAIL:
        case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
        case WIFI_REASON_HANDSHAKE_TIMEOUT:
        case WIFI_REASON_MIC_FAILURE:
            why = "wrong password?";
            break;
        default:
            why = "other";
            break;
        }
        ESP_LOGW(TAG, "Disconnected (reason %d: %s, rssi %d), retrying", ev->reason, why, ev->rssi);
        ui_set_info("Joining %s", s_ssid);
        ui_set_status("Wi-Fi fail %d: %s", ev->reason, why);
        int delay_ms = (++s_failures <= FAST_RETRIES) ? RETRY_FAST_MS : RETRY_SLOW_MS;
        esp_timer_start_once(s_retry_timer, (uint64_t)delay_ms * 1000);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = (ip_event_got_ip_t *)data;
        ESP_LOGI(TAG, "Got IP " IPSTR, IP2STR(&ev->ip_info.ip));
        ui_set_info("IP " IPSTR, IP2STR(&ev->ip_info.ip));
        ui_set_status("%s", "");
        s_failures = 0;
        s_own_leave = false;
        s_connected = true;
        xEventGroupSetBits(s_events, CONNECTED_BIT);
        uint8_t chan = 0;
        wifi_second_chan_t second;
        if (esp_wifi_get_channel(&chan, &second) == ESP_OK && chan && chan != s_home_chan) {
            s_home_chan = chan;                 /* remembered for sync without the network */
            nvs_put_u8("chan", chan);
            ESP_LOGI(TAG, "Network channel %d saved", chan);
        }
    }
}

static void apply_network(void)
{
    wifi_config_t cfg = {0};
    strlcpy((char *)cfg.sta.ssid, s_ssid, sizeof(cfg.sta.ssid));
    strlcpy((char *)cfg.sta.password, s_pass, sizeof(cfg.sta.password));
    cfg.sta.threshold.authmode = s_pass[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    esp_wifi_set_config(WIFI_IF_STA, &cfg);
}

/* Bring the radio up (once); it joins s_ssid, if set, when it has started */
static void radio_start(void)
{
    if (s_radio_up) {
        return;
    }
    const esp_timer_create_args_t targs = {.callback = retry_connect, .name = "wifi_retry"};
    ESP_ERROR_CHECK(esp_timer_create(&targs, &s_retry_timer));

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_t *netif = esp_netif_create_default_wifi_sta();
    esp_netif_set_hostname(netif, wifi_hostname());

    /* mDNS: answer to <hostname>.local on the network, whatever the IP is,
     * and advertise the OTA web server */
    ESP_ERROR_CHECK(mdns_init());
    mdns_hostname_set(wifi_hostname());
    mdns_instance_name_set("T-Display MIDI controller");
    mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0);
    ESP_LOGI(TAG, "mDNS name: %s.local", wifi_hostname());

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    apply_network();
    s_radio_up = true;                          /* before the STA_START event */
    ESP_ERROR_CHECK(esp_wifi_start());
    if (s_on_started) {
        s_on_started();
    }
}

bool wifi_start(wifi_started_cb_t on_started)
{
    s_events = xEventGroupCreate();
    s_lock = xSemaphoreCreateMutex();
    s_on_started = on_started;
    load_settings();
    if (!want_join()) {
        ESP_LOGI(TAG, "%s", s_off ? "Wi-Fi switched off" : "No Wi-Fi network set up (INFO screen, then GPIO0)");
        show_idle_info();
        return false;
    }
    radio_start();
    return true;
}

void wifi_radio_on(void)
{
    if (s_events) {                             /* after wifi_start */
        radio_start();
    }
}

bool wifi_wait_connected(TickType_t timeout)
{
    EventBits_t bits = xEventGroupWaitBits(s_events, CONNECTED_BIT, pdFALSE, pdTRUE, timeout);
    return bits & CONNECTED_BIT;
}

const char *wifi_ssid(void)     { return s_ssid; }
const char *wifi_password(void) { return s_pass; }

/* Leave the current network (if any) and join s_ssid (if set) */
static void rejoin(void)
{
    esp_timer_stop(s_retry_timer);
    s_failures = 0;
    if (s_connected) {
        s_own_leave = true;
    }
    esp_wifi_disconnect();
    apply_network();
    ui_set_status("%s", "");
    if (want_join()) {
        ui_set_info("Joining %s", s_ssid);
        esp_wifi_connect();
    } else {
        park_channel();
        show_idle_info();
    }
}

void wifi_set_network(const char *ssid, const char *password)
{
    strlcpy(s_ssid, ssid, sizeof(s_ssid));
    strlcpy(s_pass, password, sizeof(s_pass));
    nvs_put("ssid", s_ssid);
    nvs_put("pass", s_pass);
    if (s_off) {
        s_off = false;                          /* Connect also switches Wi-Fi on */
        nvs_put_u8("off", 0);
    }
    ESP_LOGI(TAG, "Network saved: %s", s_ssid);
    if (s_radio_up) {
        rejoin();
    } else {
        radio_start();                          /* joins when the radio has started */
    }
}

void wifi_forget(void)
{
    nvs_put("ssid", NULL);
    nvs_put("pass", NULL);
    nvs_put("ota", NULL);
    nvs_put("off", NULL);
    nvs_put("chan", NULL);
    load_settings();                            /* the built-in network, if any */
    ESP_LOGI(TAG, "Saved network forgotten");
    if (s_radio_up) {
        rejoin();
    } else if (want_join()) {
        radio_start();                          /* the built-in network */
    } else {
        show_idle_info();
    }
}

bool wifi_enabled(void) { return !s_off; }

void wifi_set_enabled(bool on)
{
    if (on == !s_off) {
        return;
    }
    s_off = !on;
    nvs_put_u8("off", s_off);
    ESP_LOGI(TAG, "Wi-Fi switched %s", on ? "on" : "off");
    if (s_radio_up) {
        rejoin();                               /* off: leave and stop searching */
    } else if (want_join()) {
        radio_start();
    } else {
        show_idle_info();
    }
}

const char *wifi_ota_password(void)  { return s_ota; }
bool wifi_ota_password_saved(void)   { return s_ota_saved; }

void wifi_set_ota_password(const char *password)
{
    strlcpy(s_ota, password, sizeof(s_ota));
    s_ota_saved = true;
    nvs_put("ota", s_ota);
}

bool wifi_scan_start(void (*on_done)(void))
{
    s_scan_done = on_done;
    radio_start();
    esp_timer_stop(s_retry_timer);
    s_scanning = true;
    if (!s_connected) {
        esp_wifi_disconnect();                  /* a connection attempt blocks scanning */
    }
    const wifi_scan_config_t sc = {.show_hidden = false};
    esp_err_t err = esp_wifi_scan_start(&sc, false);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Scan failed: %s", esp_err_to_name(err));
        s_scanning = false;
        if (want_join() && !s_connected) {
            esp_wifi_connect();
        }
        return false;
    }
    return true;
}

int wifi_scan_results(wifi_net_t *out, int max)
{
    if (!s_lock) {
        return 0;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int n = s_num_nets < max ? s_num_nets : max;
    memcpy(out, s_nets, n * sizeof(*out));
    xSemaphoreGive(s_lock);
    return n;
}
