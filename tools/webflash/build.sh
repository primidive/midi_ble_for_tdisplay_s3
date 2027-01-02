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
rm -rf $OUT && mkdir -p $OUT
# The parts are flashed separately at their own offsets, so the board's
# settings (NVS: Wi-Fi network, OTA password, last slot...) between them are
# kept unless the user ticks "erase". The app is also the file for updating
# over Wi-Fi (the board's own upload page), so it is attached to the release.
APP=midi_controller_v$VER.bin
cp $TMP/build/bootloader/bootloader.bin $TMP/build/partition_table/partition-table.bin \
   $TMP/build/ota_data_initial.bin $OUT/
cp $TMP/build/midi_controller.bin $OUT/$APP
grep -E '^0x' $TMP/build/flash_args | sed "s#midi_controller.bin#$APP#; s#[^ ]*/##" > $OUT/parts.txt

# refuse to publish if a private value slipped in
python3 -I - "$OUT" "$REPO" <<'PY2'
import re, sys, os, shutil
out, repo = sys.argv[1:3]
data = b''.join(open(os.path.join(out, f), 'rb').read() for f in os.listdir(out) if f.endswith('.bin'))
bad = []
sec = os.path.join(repo, 'main', 'user_secrets.h')
if os.path.exists(sec):
    for k, v in re.findall(r'#define\s+(USER_WIFI_SSID|USER_WIFI_PASSWORD)\s+"([^"]*)"', open(sec).read()):
        if len(v) >= 3 and v.encode() in data:
            bad.append(k)
if bad:
    shutil.rmtree(out)
    sys.exit('private value found in the firmware (' + ', '.join(bad) + '); files deleted')
PY2

# manifests: one per version (kept for every release), plus manifest.json = latest;
# versions.json lists all versions, newest first, for the page's version menu
python3 -I - "$INST" "$VER" <<'PY2'
import json, os, sys, datetime
inst, ver = sys.argv[1:3]
out = os.path.join(inst, 'firmware', 'v' + ver)
parts = []
for line in open(os.path.join(out, 'parts.txt')):
    off, name = line.split()
    parts.append({"path": name, "offset": int(off, 16)})
os.remove(os.path.join(out, 'parts.txt'))
def manifest(ver, parts):
    return {"name": "BLE MIDI controller", "version": ver,
            "new_install_prompt_erase": True, "new_install_improv_wait_time": 0,
            "builds": [{"chipFamily": "ESP32-S3", "parts": parts}]}
json.dump(manifest(ver, parts), open(os.path.join(out, 'manifest.json'), 'w'), indent=2)
vf = os.path.join(inst, 'versions.json')
vers = json.load(open(vf)) if os.path.exists(vf) else []
vers = [v for v in vers if v['version'] != ver]
vers.append({"version": ver, "date": datetime.date.today().isoformat(),
             "manifest": f"firmware/v{ver}/manifest.json"})
key = lambda v: [int(x) for x in v['version'].split('.')]
vers.sort(key=key, reverse=True)
json.dump(vers, open(vf, 'w'), indent=2)
# the latest version's manifest, with its paths made relative to docs/install
latest = vers[0]
m = json.load(open(os.path.join(inst, latest['manifest'])))
base = os.path.dirname(latest['manifest'])
for b in m['builds']:
    for p in b['parts']:
        p['path'] = base + '/' + p['path']
json.dump(m, open(os.path.join(inst, 'manifest.json'), 'w'), indent=2)
print('versions:', ', '.join(v['version'] for v in vers))
PY2

echo "done: $OUT"
echo "attach $OUT/$APP to the GitHub release (update over Wi-Fi on the board's page)"
