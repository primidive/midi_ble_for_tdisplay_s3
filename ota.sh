#!/usr/bin/env bash
# Build the firmware and push it to a board over Wi-Fi.
# Usage: ./ota.sh [board] [device-ip-or-hostname] [--no-build]
#   board   : omit (or "dev0") for the first board - settings in sdkconfig,
#             built in build/; "dev1", "dev2", ... use sdkconfig.dev1 and
#             build_dev1/ etc. Each settings file holds that board's
#             Bluetooth name, hostname and CardKB2 pins.
#   address : defaults to <that board's CONFIG_DEVICE_HOSTNAME>.local
set -euo pipefail
cd "$(dirname "$0")"

SDKCONFIG=sdkconfig
BUILD=build
if [[ "${1:-}" =~ ^dev[0-9]+$ ]]; then
    if [[ "$1" != dev0 ]]; then
        SDKCONFIG="sdkconfig.$1"
        BUILD="build_$1"
    fi
    shift
fi
[[ -f "$SDKCONFIG" ]] || { echo "No settings file $SDKCONFIG for this board" >&2; exit 1; }

if [[ $# -eq 0 || "$1" == --* ]]; then
    HOST="$(sed -n 's/^CONFIG_DEVICE_HOSTNAME="\(.*\)"$/\1/p' "$SDKCONFIG").local"
else
    HOST="$1"; shift
fi
IDF=(idf.py -B "$BUILD" -D SDKCONFIG="$SDKCONFIG")
echo "Board settings: $SDKCONFIG  ($(sed -n 's/^CONFIG_BLE_MIDI_NAME="\(.*\)"$/\1/p' "$SDKCONFIG"))"

if [[ "${1:-}" != "--no-build" ]]; then
    if ! command -v idf.py >/dev/null; then
        # Activate ESP-IDF (same as the 'esp' shell function in ~/esp/activate.zsh)
        export PATH="$HOME/esp/prereqs/bin:$HOME/esp/dfu/darwin_arm64:$HOME/esp/eim-0.23.4:$PATH"
        set +u; source "$HOME/.espressif/tools/activate_idf_v6.1.1.sh" >/dev/null; set -u
    fi
    command -v idf.py >/dev/null || { echo "idf.py not found - run 'esp' first to activate ESP-IDF" >&2; exit 1; }
    # Refuse to build a firmware with no Wi-Fi: it couldn't be updated over
    # Wi-Fi again (Wi-Fi details: main/user_config.h or main/user_secrets.h)
    if [[ ! -f main/user_secrets.h ]] &&
       grep -qE '^#define USER_WIFI_SSID[[:space:]]+""' main/user_config.h; then
        echo "No Wi-Fi network set: fill in USER_WIFI_SSID in main/user_config.h" >&2
        exit 1
    fi
    "${IDF[@]}" build
fi

BIN="$BUILD/midi_controller.bin"
PW=$(sed -n 's/^CONFIG_OTA_PASSWORD="\(.*\)"$/\1/p' "$SDKCONFIG")

echo "Uploading $BIN ($(stat -f%z "$BIN") bytes) to http://${HOST}/update ..."
# Wi-Fi shares the radio with Bluetooth MIDI, so uploads are slower and can
# occasionally drop - retry a couple of times.
for attempt in 1 2 3; do
    if curl --fail-with-body -sS --max-time 180 \
         -H "X-OTA-Password: ${PW}" \
         -H "Content-Type: application/octet-stream" \
         --data-binary @"$BIN" \
         "http://${HOST}/update"; then
        exit 0
    fi
    echo "Upload attempt $attempt failed" >&2
    sleep 3
done
exit 1
