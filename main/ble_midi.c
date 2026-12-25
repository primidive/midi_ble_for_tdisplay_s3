#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "ble_midi.h"

static const char *TAG = "ble_midi";

/* 03B80E5A-EDE8-4B33-A751-6CE34EC4C700 (bytes little-endian) */
static const ble_uuid128_t MIDI_SVC_UUID = BLE_UUID128_INIT(
    0x00, 0xC7, 0xC4, 0x4E, 0xE3, 0x6C, 0x51, 0xA7, 0x33, 0x4B, 0xE8, 0xED, 0x5A, 0x0E, 0xB8, 0x03);
/* 7772E5DB-3868-4112-A1A9-F2669D106BF3 */
static const ble_uuid128_t MIDI_CHR_UUID = BLE_UUID128_INIT(
    0xF3, 0x6B, 0x10, 0x9D, 0x66, 0xF2, 0xA9, 0xA1, 0x12, 0x41, 0x68, 0x38, 0xDB, 0xE5, 0x72, 0x77);

static uint16_t s_chr_handle;
static uint16_t s_conn = BLE_HS_CONN_HANDLE_NONE;
static volatile bool s_subscribed;
static ble_midi_state_t s_state = BLE_MIDI_WAITING;
static uint8_t s_own_addr_type;
static ble_midi_status_cb_t s_on_status;
static SemaphoreHandle_t s_send_lock;

static void advertise(void);
void ble_store_config_init(void);     /* NimBLE's flash-backed bond storage */

/* ---- GATT ---- */
static int midi_chr_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    /* Reads must return an empty payload; incoming MIDI (writes) is ignored. */
    return 0;
}

static const struct ble_gatt_svc_def s_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &MIDI_SVC_UUID.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = &MIDI_CHR_UUID.u,
                .access_cb = midi_chr_access,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &s_chr_handle,
            },
            {0},
        },
    },
    {0},
};

/* ---- GAP ---- */
static void set_state(ble_midi_state_t st)
{
    static const char *const names[] = {"waiting", "connecting", "connected"};
    s_subscribed = (st == BLE_MIDI_CONNECTED);
    if (s_state != st) {
        s_state = st;
        ESP_LOGI(TAG, "MIDI host %s", names[st]);
        if (s_on_status) {
            s_on_status(st);
        }
    }
}

static int gap_event(struct ble_gap_event *ev, void *arg)
{
    switch (ev->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (ev->connect.status == 0) {
            s_conn = ev->connect.conn_handle;
            ESP_LOGI(TAG, "Connected");
            set_state(BLE_MIDI_CONNECTING);
            /* Ask for a short connection interval (7.5-15 ms) for low latency */
            struct ble_gap_upd_params p = {
                .itvl_min = 6, .itvl_max = 12, .latency = 0, .supervision_timeout = 200,
            };
            ble_gap_update_params(s_conn, &p);
        } else {
            advertise();
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "Disconnected (reason 0x%x)", ev->disconnect.reason);
        s_conn = BLE_HS_CONN_HANDLE_NONE;
        set_state(BLE_MIDI_WAITING);
        advertise();
        break;
    case BLE_GAP_EVENT_SUBSCRIBE:
        if (ev->subscribe.attr_handle == s_chr_handle) {
            set_state(ev->subscribe.cur_notify ? BLE_MIDI_CONNECTED : BLE_MIDI_CONNECTING);
        }
        break;
    case BLE_GAP_EVENT_ENC_CHANGE:
        ESP_LOGI(TAG, "Encryption %s (status %d)", ev->enc_change.status == 0 ? "on" : "failed",
                 ev->enc_change.status);
        break;
    case BLE_GAP_EVENT_REPEAT_PAIRING: {
        /* The host is pairing again although we already have a bond for it
         * (e.g. it forgot the device). Drop our old keys and accept. */
        struct ble_gap_conn_desc desc;
        if (ble_gap_conn_find(ev->repeat_pairing.conn_handle, &desc) == 0) {
            ble_store_util_delete_peer(&desc.peer_id_addr);
        }
        ESP_LOGI(TAG, "Host re-pairing - replaced old bond");
        return BLE_GAP_REPEAT_PAIRING_RETRY;
    }
    case BLE_GAP_EVENT_MTU:
        ESP_LOGI(TAG, "MTU %u", ev->mtu.value);
        break;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        advertise();
        break;
    default:
        break;
    }
    return 0;
}

static void advertise(void)
{
    /* Advertising packet: flags + MIDI service UUID; scan response: name */
    struct ble_hs_adv_fields fields = {0};
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.uuids128 = &MIDI_SVC_UUID;
    fields.num_uuids128 = 1;
    fields.uuids128_is_complete = 1;
    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "adv fields rc=%d", rc);
        return;
    }

    struct ble_hs_adv_fields rsp = {0};
    const char *name = ble_svc_gap_device_name();
    rsp.name = (const uint8_t *)name;
    rsp.name_len = strlen(name);
    rsp.name_is_complete = 1;
    rc = ble_gap_adv_rsp_set_fields(&rsp);
    if (rc != 0) {
        ESP_LOGE(TAG, "scan rsp fields rc=%d", rc);
        return;
    }

    struct ble_gap_adv_params adv = {
        .conn_mode = BLE_GAP_CONN_MODE_UND,
        .disc_mode = BLE_GAP_DISC_MODE_GEN,
    };
    rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER, &adv, gap_event, NULL);
    if (rc != 0 && rc != BLE_HS_EALREADY) {
        ESP_LOGE(TAG, "adv start rc=%d", rc);
    } else {
        ESP_LOGI(TAG, "Advertising as \"%s\"", name);
    }
}

static void on_sync(void)
{
    ble_hs_util_ensure_addr(0);
    ble_hs_id_infer_auto(0, &s_own_addr_type);
    advertise();
}

static void on_reset(int reason)
{
    ESP_LOGW(TAG, "BLE host reset, reason %d", reason);
}

static void host_task(void *param)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

void ble_midi_init(const char *device_name, ble_midi_status_cb_t on_status)
{
    s_on_status = on_status;
    s_send_lock = xSemaphoreCreateMutex();

    ESP_ERROR_CHECK(nimble_port_init());
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;

    /* Pairing: "just works" (no PIN), bonded, keys saved to flash */
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;

    ble_svc_gap_init();
    ble_svc_gatt_init();
    ESP_ERROR_CHECK(ble_gatts_count_cfg(s_svcs));
    ESP_ERROR_CHECK(ble_gatts_add_svcs(s_svcs));
    ESP_ERROR_CHECK(ble_svc_gap_device_name_set(device_name));

    ble_store_config_init();
    nimble_port_freertos_init(host_task);
}

bool ble_midi_connected(void)
{
    return s_subscribed;
}

/* ---- Sending ---- */
static size_t midi_msg_len(uint8_t status)
{
    switch (status & 0xF0) {
    case 0xC0:            /* program change */
    case 0xD0:            /* channel pressure */
        return 2;
    default:              /* note on/off, poly pressure, CC, pitch bend */
        return 3;
    }
}

static void notify(const uint8_t *pkt, size_t len)
{
    for (int attempt = 0; attempt < 20; attempt++) {
        if (!s_subscribed || s_conn == BLE_HS_CONN_HANDLE_NONE) {
            return;
        }
        struct os_mbuf *om = ble_hs_mbuf_from_flat(pkt, len);
        if (om) {
            int rc = ble_gatts_notify_custom(s_conn, s_chr_handle, om);   /* consumes om */
            if (rc == 0) {
                return;
            }
            if (rc != BLE_HS_ENOMEM && rc != BLE_HS_EBUSY) {
                ESP_LOGW(TAG, "notify rc=%d", rc);
                return;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(10));   /* buffers full - let the stack drain (1 tick) */
    }
    ESP_LOGW(TAG, "notify dropped (stack busy)");
}

void ble_midi_send(const uint8_t *msgs, size_t len)
{
    if (!s_subscribed) {
        return;
    }
    xSemaphoreTake(s_send_lock, portMAX_DELAY);

    uint16_t mtu = ble_att_mtu(s_conn);
    size_t max = (mtu > 3 ? mtu : 23) - 3;
    if (max > 128) {
        max = 128;
    }
    uint8_t pkt[128];
    size_t n = 0;
    bool more = false;

    uint32_t ms = (uint32_t)(esp_timer_get_time() / 1000) & 0x1FFF;   /* 13-bit timestamp */
    const uint8_t header = 0x80 | (uint8_t)(ms >> 7);
    const uint8_t ts_low = 0x80 | (uint8_t)(ms & 0x7F);

    size_t i = 0;
    while (i < len) {
        size_t mlen = midi_msg_len(msgs[i]);
        if (i + mlen > len) {
            break;                                  /* truncated message */
        }
        if (n > 0 && n + 1 + mlen > max) {          /* packet full: send it */
            notify(pkt, n);
            n = 0;
            more = true;
        }
        if (more) {
            vTaskDelay(pdMS_TO_TICKS(10));          /* pace long bursts (slot loads) */
            more = false;
        }
        if (n == 0) {
            pkt[n++] = header;
        }
        pkt[n++] = ts_low;                          /* each message gets a timestamp */
        memcpy(&pkt[n], &msgs[i], mlen);
        n += mlen;
        i += mlen;
    }
    if (n > 0) {
        notify(pkt, n);
    }
    xSemaphoreGive(s_send_lock);
}
