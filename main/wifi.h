#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"

/*
 * Wi-Fi in station mode.
 *
 * The network comes from the Wi-Fi setup screen (saved in flash, NVS
 * namespace "wifi") or, if nothing is saved there, from USER_WIFI_SSID /
 * USER_WIFI_PASSWORD in user_config.h (user_secrets.h). The radio only
 * starts once there is a network to join, or when the setup screen scans.
 */

/* Called once, the first time the radio starts (start the web server and
 * ESP-NOW sync here). Runs in the task that started the radio. */
typedef void (*wifi_started_cb_t)(void);

/* Start Wi-Fi if a network is configured. Returns false if none is. */
bool wifi_start(wifi_started_cb_t on_started);
/* Turn the radio on without a network (for ESP-NOW sync). While not on a
 * network it waits on the saved network's channel (remembered when it was
 * last joined), or SYNC_CHANNEL if there is none, so boards set up the same
 * way hear each other; on a network it uses the network's channel. */
#define SYNC_CHANNEL 1
void wifi_radio_on(void);
/* Block until an IP address is obtained or the timeout expires. */
bool wifi_wait_connected(TickType_t timeout);

/* The network being used ("" = none) and its password */
const char *wifi_ssid(void);
const char *wifi_password(void);
/* Save a network to flash and join it (starts the radio if needed). */
void wifi_set_network(const char *ssid, const char *password);
/* Wi-Fi on / off (saved). Off: no network is joined or searched for; the
 * radio is then only used for ESP-NOW sync. Saving a network switches it on. */
bool wifi_enabled(void);
void wifi_set_enabled(bool on);
/* Remove the saved network, OTA password, on/off and channel. Falls back to the built-in
 * network, if the firmware has one; otherwise Wi-Fi disconnects. */
void wifi_forget(void);

/* OTA password: the one saved by the setup screen, or CONFIG_OTA_PASSWORD */
const char *wifi_ota_password(void);
bool wifi_ota_password_saved(void);     /* true if it came from the setup screen */
void wifi_set_ota_password(const char *password);

/* Scan for networks (starts the radio if needed). on_done runs in the Wi-Fi
 * event task when the results are ready. Returns false if it couldn't start. */
bool wifi_scan_start(void (*on_done)(void));
typedef struct {
    char ssid[33];
    int8_t rssi;
    bool open;          /* no password */
} wifi_net_t;
/* Copy the last scan's networks (strongest first, no duplicates or hidden
 * networks). Returns how many were copied. */
int wifi_scan_results(wifi_net_t *out, int max);

/* Names with the MAC suffix (menuconfig DEVICE_NAME_MAC_SUFFIX), e.g.
 * "BLE MIDI A1B2" and "tdisplay-s3-a1b2". Usable before wifi_start. */
const char *wifi_ble_name(void);
const char *wifi_hostname(void);
