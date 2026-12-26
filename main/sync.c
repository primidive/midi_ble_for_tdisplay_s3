#include <string.h>
#include "esp_log.h"
#include "esp_now.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "sync.h"

static const char *TAG = "sync";
static const uint8_t BROADCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

static bool s_started;
static bool s_low_latency;
static uint16_t s_count;
static sync_rx_cb_t s_cb;

static void apply_power_save(void)
{
    if (!s_started) {
        return;
    }
    esp_err_t err = esp_wifi_set_ps(s_low_latency ? WIFI_PS_NONE : WIFI_PS_MIN_MODEM);
    ESP_LOGI(TAG, "Wi-Fi power save %s: %s", s_low_latency ? "off (follower)" : "on",
             esp_err_to_name(err));
}

static void on_recv(const esp_now_recv_info_t *info, const uint8_t *data, int len)
{
    const int64_t now = esp_timer_get_time();
    if (!s_cb || len != sizeof(sync_pkt_t)) {
        return;
    }
    sync_pkt_t pkt;
    memcpy(&pkt, data, sizeof(pkt));
    if (pkt.magic == SYNC_MAGIC) {
        s_cb(&pkt, now);
    }
}

bool sync_start(sync_rx_cb_t cb)
{
    s_cb = cb;
    esp_err_t err = esp_now_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "ESP-NOW start failed: %s", esp_err_to_name(err));
        return false;
    }
    esp_now_register_recv_cb(on_recv);
    esp_now_peer_info_t peer = {0};
    memcpy(peer.peer_addr, BROADCAST, sizeof(BROADCAST));
    peer.channel = 0;                    /* the channel Wi-Fi is on */
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;
    err = esp_now_add_peer(&peer);
    if (err != ESP_OK && err != ESP_ERR_ESPNOW_EXIST) {
        ESP_LOGE(TAG, "ESP-NOW broadcast peer failed: %s", esp_err_to_name(err));
        return false;
    }
    s_started = true;
    apply_power_save();
    ESP_LOGI(TAG, "ESP-NOW sync ready");
    return true;
}

void sync_send(sync_pkt_t *pkt)
{
    if (!s_started) {
        return;
    }
    pkt->magic = SYNC_MAGIC;
    pkt->count = s_count++;
    esp_now_send(BROADCAST, (const uint8_t *)pkt, sizeof(*pkt));
}

void sync_set_low_latency(bool on)
{
    if (on != s_low_latency) {
        s_low_latency = on;
        apply_power_save();
    }
}
