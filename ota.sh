#!/usr/bin/env bash
# Build the firmware and push it to the device over Wi-Fi.
# Usage: ./ota.sh [device-ip-or-hostname] [--no-build]
#   With no address, the device is found by name: <CONFIG_DEVICE_HOSTNAME>.local
set -euo pipefail
cd "$(dirname "$0")"

if [[ $# -eq 0 || "$1" == --* ]]; then
    HOST="$(sed -n 's/^CONFIG_DEVICE_HOSTNAME="\(.*\)"$/\1/p' sdkconfig).local"
else
    HOST="$1"; shift
fi

if [[ "${1:-}" != "--no-build" ]]; then
    if ! command -v idf.py >/dev/null; then
        # Activate ESP-IDF (same as the 'esp' shell function in ~/esp/activate.zsh)
        export PATH="$HOME/esp/prereqs/bin:$HOME/esp/dfu/darwin_arm64:$HOME/esp/eim-0.23.4:$PATH"
        set +u; source "$HOME/.espressif/tools/activate_idf_v6.1.1.sh" >/dev/null; set -u
    fi
    command -v idf.py >/dev/null || { echo "idf.py not found - run 'esp' first to activate ESP-IDF" >&2; exit 1; }
    # Wi-Fi details come from environment variables (see ~/.zshrc). Refuse to
    # build without them: the board would come up with no Wi-Fi.
    if [[ -z "${WIFI_SSID:-}" ]]; then
        echo "WIFI_SSID is not set. Add to ~/.zshrc:  export WIFI_SSID='...'  export WIFI_PASSWORD='...'" >&2
        exit 1
    fi
    # Re-read them into the build if they changed since the last build
    ENV_HASH=$(printf '%s\n%s' "$WIFI_SSID" "${WIFI_PASSWORD:-}" | shasum | cut -c1-40)
    if [[ ! -f build/.wifi_env || "$(cat build/.wifi_env)" != "$ENV_HASH" ]]; then
        idf.py reconfigure >/dev/null
        echo "$ENV_HASH" > build/.wifi_env
    fi
    idf.py build
fi

BIN=build/midi_controller.bin
PW=$(sed -n 's/^CONFIG_OTA_PASSWORD="\(.*\)"$/\1/p' sdkconfig)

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
