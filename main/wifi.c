#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "mdns.h"
#include "ui.h"
#include "wifi.h"
#include "user_config.h"

static const char *TAG = "wifi";
#define CONNECTED_BIT BIT0

static EventGroupHandle_t s_events;
static esp_timer_handle_t s_retry_timer;
static int s_failures;

/* Retry quickly at first, then every 30 s so a missing network doesn't keep
 * the radio busy scanning (which would add Bluetooth MIDI latency). */
#define RETRY_FAST_MS   1000
#define RETRY_SLOW_MS   30000
#define FAST_RETRIES    5

static void retry_connect(void *arg)
{
    esp_wifi_connect();
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        ui_set_info("Joining %s", USER_WIFI_SSID);
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *ev = (wifi_event_sta_disconnected_t *)data;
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
        xEventGroupClearBits(s_events, CONNECTED_BIT);
        ESP_LOGW(TAG, "Disconnected (reason %d: %s, rssi %d), retrying", ev->reason, why, ev->rssi);
        ui_set_info("Joining %s", USER_WIFI_SSID);
        ui_set_status("Wi-Fi fail %d: %s", ev->reason, why);
        int delay_ms = (++s_failures <= FAST_RETRIES) ? RETRY_FAST_MS : RETRY_SLOW_MS;
        esp_timer_start_once(s_retry_timer, (uint64_t)delay_ms * 1000);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = (ip_event_got_ip_t *)data;
        ESP_LOGI(TAG, "Got IP " IPSTR, IP2STR(&ev->ip_info.ip));
        ui_set_info("IP " IPSTR, IP2STR(&ev->ip_info.ip));
        ui_set_status("%s", "");
        s_failures = 0;
        xEventGroupSetBits(s_events, CONNECTED_BIT);
    }
}

bool wifi_start(void)
{
    s_events = xEventGroupCreate();
    if (strlen(USER_WIFI_SSID) == 0) {
        ESP_LOGE(TAG, "No Wi-Fi SSID configured - run 'idf.py menuconfig'");
        return false;
    }

    const esp_timer_create_args_t targs = {.callback = retry_connect, .name = "wifi_retry"};
    ESP_ERROR_CHECK(esp_timer_create(&targs, &s_retry_timer));

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_t *netif = esp_netif_create_default_wifi_sta();
    esp_netif_set_hostname(netif, CONFIG_DEVICE_HOSTNAME);

    /* mDNS: answer to <hostname>.local on the network, whatever the IP is,
     * and advertise the OTA web server */
    ESP_ERROR_CHECK(mdns_init());
    mdns_hostname_set(CONFIG_DEVICE_HOSTNAME);
    mdns_instance_name_set("T-Display MIDI controller");
    mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0);
    ESP_LOGI(TAG, "mDNS name: %s.local", CONFIG_DEVICE_HOSTNAME);

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));

    wifi_config_t cfg = {0};
    strlcpy((char *)cfg.sta.ssid, USER_WIFI_SSID, sizeof(cfg.sta.ssid));
    strlcpy((char *)cfg.sta.password, USER_WIFI_PASSWORD, sizeof(cfg.sta.password));
    cfg.sta.threshold.authmode = strlen(USER_WIFI_PASSWORD) ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    return true;
}

bool wifi_wait_connected(TickType_t timeout)
{
    EventBits_t bits = xEventGroupWaitBits(s_events, CONNECTED_BIT, pdFALSE, pdTRUE, timeout);
    return bits & CONNECTED_BIT;
}
