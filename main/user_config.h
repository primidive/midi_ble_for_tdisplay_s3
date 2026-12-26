/*
 * MIDI controller - user settings.
 *
 * Edit the values below, then rebuild and flash (./ota.sh, or idf.py flash).
 * Text values go in double quotes; numbers without.
 *
 * Safe to share: contains no passwords.
 */
#pragma once

/* Wi-Fi network name and password are NOT set here: they come from the
 * WIFI_SSID and WIFI_PASSWORD environment variables when building (see
 * main/CMakeLists.txt), so they never end up in the project or in git.
 * Set them in ~/.zshrc, e.g.:
 *     export WIFI_SSID='MyNetwork'
 *     export WIFI_PASSWORD='my-password'
 * The ESP32-S3 only supports 2.4 GHz networks; names are case-sensitive. */

/* Settings that differ between boards - the Bluetooth MIDI name, Wi-Fi
 * hostname and CardKB2 pins - are in each board's settings file instead
 * (sdkconfig for the first board, sdkconfig.dev1 etc.), set with
 * idf.py menuconfig -> "Device network settings". */

/* Battery used for the charge estimate shown while USB is plugged in (mAh) */
#define USER_BATTERY_CAPACITY_MAH   2000

/* Net current into the battery while charging (mA): the charger's current
 * minus what the board itself uses. If the estimate reaches 100% too soon,
 * lower this; if it's still climbing after the battery is full, raise it. */
#define USER_CHARGE_CURRENT_MA      700
