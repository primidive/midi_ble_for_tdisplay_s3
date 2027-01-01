/*
 * MIDI controller - user settings.
 *
 * Edit the values below, then rebuild and flash (./ota.sh, or idf.py flash).
 * Text values go in double quotes; numbers without.
 *
 * If you share your copy of the project (e.g. on GitHub), put your Wi-Fi
 * details in main/user_secrets.h instead of here - see below.
 */
#pragma once

/* Wi-Fi network name and password. Type them between the quotes, e.g.
 *     #define USER_WIFI_SSID      "MyNetwork"
 *     #define USER_WIFI_PASSWORD  "my-password"
 * The ESP32-S3 only supports 2.4 GHz networks; names are case-sensitive.
 * Leave the SSID empty for no Wi-Fi (and no Wi-Fi updates).
 *
 * Sharing the project? Create main/user_secrets.h with the same two
 * #define lines instead. It is listed in .gitignore, so it never goes into
 * git, and when it exists it overrides the empty values below. */
#if __has_include("user_secrets.h")
#include "user_secrets.h"
#endif
#ifndef USER_WIFI_SSID
#define USER_WIFI_SSID      ""
#define USER_WIFI_PASSWORD  ""
#endif

/* Settings that differ between boards - the Bluetooth MIDI name, Wi-Fi
 * hostname and CardKB2 pins - are in each board's settings file instead
 * (sdkconfig for the first board, sdkconfig.dev1 etc.), set with
 * idf.py menuconfig -> "Device network settings". */

/* Battery used for the charge estimate shown while USB is plugged in (mAh) */
#define USER_BATTERY_CAPACITY_MAH   3000

/* Net current into the battery while charging (mA): the charger's current
 * minus what the board itself uses. If the estimate reaches 100% too soon,
 * lower this; if it's still climbing after the battery is full, raise it. */
#define USER_CHARGE_CURRENT_MA      700
