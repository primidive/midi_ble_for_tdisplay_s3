#!/bin/zsh
# Build the firmware for the browser installer (docs/install/).
#
# The project is copied to a temporary folder WITHOUT main/user_secrets.h, and
# the OTA password, Bluetooth name and hostname are set to blank / generic
# values, so the published binary holds no private details. The names get the
# end of each board's MAC address added (BLE MIDI A1B2, tdisplay-s3-a1b2).
# There is no built-in Wi-Fi network: users set one up on the board (INFO
# screen, then GPIO0), which also starts the web editor, OTA and ESP-NOW.
# Hardware settings come from sdkconfig.dev1 (or the file given as the first
# argument).
#
# Each version gets its own folder docs/install/firmware/v<version>/ (binary +
# manifest); older versions are kept so the install page can offer them.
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
       -e '/CONFIG_DEVICE_NAME_MAC_SUFFIX/d' \
       $SRC_CFG > $TMP/sdkconfig
echo 'CONFIG_DEVICE_NAME_MAC_SUFFIX=y' >> $TMP/sdkconfig

command -v idf.py >/dev/null || { echo 'run ESP-IDF export.sh first (idf.py not found)'; exit 1; }
(cd $TMP && idf.py build >$TMP/build.log 2>&1) || { tail -30 $TMP/build.log; exit 1; }

INST=$REPO/docs/install
OUT=$INST/firmware/v$VER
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

# manifests: one per version (kept for every release), plus manifest.json = latest;
# versions.json lists all versions, newest first, for the page's version menu
python3 -I - "$INST" "$VER" "$BIN" <<'PY'
import json, os, sys, datetime
inst, ver, binname = sys.argv[1:4]
def manifest(path):
    return {"name": "BLE MIDI controller (no Wi-Fi)", "version": ver,
            "new_install_prompt_erase": True, "new_install_improv_wait_time": 0,
            "builds": [{"chipFamily": "ESP32-S3", "parts": [{"path": path, "offset": 0}]}]}
json.dump(manifest(binname), open(os.path.join(inst, 'firmware', 'v' + ver, 'manifest.json'), 'w'), indent=2)
vf = os.path.join(inst, 'versions.json')
vers = json.load(open(vf)) if os.path.exists(vf) else []
vers = [v for v in vers if v['version'] != ver]
vers.append({"version": ver, "date": datetime.date.today().isoformat(),
             "manifest": f"firmware/v{ver}/manifest.json"})
key = lambda v: [int(x) for x in v['version'].split('.')]
vers.sort(key=key, reverse=True)
json.dump(vers, open(vf, 'w'), indent=2)
latest = vers[0]['version']
json.dump(manifest(f"firmware/v{latest}/midi_controller_nowifi_v{latest}.bin") | {"version": latest},
          open(os.path.join(inst, 'manifest.json'), 'w'), indent=2)
print('versions:', ', '.join(v['version'] for v in vers))
PY
echo "built docs/install/firmware/v$VER/$BIN (v$VER)"
echo "attach it to the GitHub release v$VER"
