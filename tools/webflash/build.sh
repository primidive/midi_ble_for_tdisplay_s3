#!/bin/zsh
# Build the Wi-Fi-free firmware for the browser installer (docs/install/).
#
# The project is copied to a temporary folder WITHOUT main/user_secrets.h, and
# the OTA password, Bluetooth name and hostname are set to blank / generic
# values, so the published binary holds no private details. Wi-Fi and ESP-NOW
# never start in this build (no network name). Hardware settings come from
# sdkconfig.dev1 (or the file given as the first argument).
#
# usage (in a shell where ESP-IDF's export.sh has been sourced):
#   tools/webflash/build.sh [sdkconfig-file]
set -e
REPO=${0:A:h:h:h}
SRC_CFG=${1:-$REPO/sdkconfig.dev1}
VER=$(sed -n 's/.*PROJECT_VER "\([^"]*\)".*/\1/p' $REPO/CMakeLists.txt)
TMP=$(mktemp -d)
trap 'rm -rf $TMP' EXIT

mkdir -p $TMP/main
cp $REPO/CMakeLists.txt $REPO/partitions.csv $REPO/sdkconfig.defaults $TMP/
[[ -f $REPO/dependencies.lock ]] && cp $REPO/dependencies.lock $TMP/
cp $REPO/main/*.c $REPO/main/*.h $REPO/main/CMakeLists.txt $REPO/main/Kconfig.projbuild \
   $REPO/main/idf_component.yml $TMP/main/
rm -f $TMP/main/user_secrets.h
sed -E -e 's/^CONFIG_OTA_PASSWORD=.*/CONFIG_OTA_PASSWORD=""/' \
       -e 's/^CONFIG_BLE_MIDI_NAME=.*/CONFIG_BLE_MIDI_NAME="BLE MIDI"/' \
       -e 's/^CONFIG_DEVICE_HOSTNAME=.*/CONFIG_DEVICE_HOSTNAME="tdisplay-s3"/' \
       $SRC_CFG > $TMP/sdkconfig

command -v idf.py >/dev/null || { echo 'run ESP-IDF export.sh first (idf.py not found)'; exit 1; }
(cd $TMP && idf.py build >/dev/null)

OUT=$REPO/docs/install/firmware
mkdir -p $OUT
BIN=midi_controller_nowifi_v$VER.bin
(cd $TMP/build && python -m esptool --chip esp32s3 merge-bin -o $OUT/$BIN @flash_args >/dev/null)

# refuse to publish if a private value slipped in
python3 -I - "$OUT/$BIN" "$REPO" <<'PY'
import re, sys, os
binf, repo = sys.argv[1:3]
data = open(binf, 'rb').read()
bad = []
sec = os.path.join(repo, 'main', 'user_secrets.h')
if os.path.exists(sec):
    for k, v in re.findall(r'#define\s+(USER_WIFI_SSID|USER_WIFI_PASSWORD)\s+"([^"]*)"', open(sec).read()):
        if len(v) >= 3 and v.encode() in data:
            bad.append(k)
if bad:
    os.remove(binf)
    sys.exit('private value found in the binary (' + ', '.join(bad) + '); binary deleted')
PY

# point the manifest at the new file (old binaries are removed)
find $OUT -name 'midi_controller_nowifi_v*.bin' ! -name $BIN -delete
cat > $REPO/docs/install/manifest.json <<JSON
{
  "name": "BLE MIDI controller (no Wi-Fi)",
  "version": "$VER",
  "new_install_prompt_erase": true,
  "new_install_improv_wait_time": 0,
  "builds": [
    {
      "chipFamily": "ESP32-S3",
      "parts": [{ "path": "firmware/$BIN", "offset": 0 }]
    }
  ]
}
JSON
echo "built docs/install/firmware/$BIN (v$VER)"
