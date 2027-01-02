/*
 * Sequencer sync between boards over ESP-NOW (Wi-Fi radio, board to board, no
 * router needed). Both boards must be on the same channel: a board on a
 * network uses the network's channel, one without a network SYNC_CHANNEL
 * (wifi.h). The radio is started for sync even without a network.
 *
 * The leader broadcasts a small packet at every sequencer step (and a
 * heartbeat while stopped); followers lock their own step timer to it.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define SYNC_MAGIC 0x3159534Du          /* "MSY1" */

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t playing;                    /* leader's sequencer running */
    uint8_t step;                       /* step being played (0-31) */
    uint8_t pass;                       /* repeat of the 32 steps (0-3) */
    uint8_t reserved;
    uint16_t bpm;                       /* leader's tempo */
    uint16_t count;                     /* packet counter */
    uint32_t since_us;                  /* time since the step started, when sent */
} sync_pkt_t;

/* Called from the Wi-Fi task with a received packet and when it arrived */
typedef void (*sync_rx_cb_t)(const sync_pkt_t *pkt, int64_t rx_us);

/* Start ESP-NOW (call after esp_wifi_start). */
bool sync_start(sync_rx_cb_t cb);

/* Broadcast a packet (ignored until sync_start succeeded). */
void sync_send(sync_pkt_t *pkt);

/* Followers keep the Wi-Fi radio awake so packets arrive on time
 * (uses more power); others let it sleep between beacons. */
void sync_set_low_latency(bool on);
