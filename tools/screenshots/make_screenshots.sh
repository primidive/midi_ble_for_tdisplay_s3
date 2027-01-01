#!/bin/bash
# Render the device's screens to docs/images/*.png for the user guide.
# Needs a C compiler (cc) and python3. Uses the real drawing code from main/.
set -euo pipefail
cd "$(dirname "$0")"
ROOT=../..
M=$ROOT/main
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

# The drawing half of display.c, with the framebuffer in plain memory
{ echo '#include <string.h>'; echo '#include "display.h"'; echo '#include "font8x8.h"'
  echo 'uint16_t s_fb_mem[DISPLAY_W * DISPLAY_H]; static uint16_t *s_fb = s_fb_mem;'
  awk '/^void display_fill\(/{f=1} /^void display_flush\(/{f=0} f' $M/display.c
  echo 'void display_flush(void) {}'
  echo 'void display_init(void) {}'
  echo 'void display_backlight(int on) { (void)on; }'; } > "$WORK/display_sim.c"
# The factory presets (button tables, titles, BPM, sequencer) from presets.c + midi_init.h
awk '/^#define numButtons/{f=1} /^static void slot_path/{f=0} f' $M/presets.c |
    grep -vE 'nvs_handle_t|SemaphoreHandle_t|presets_changed_cb_t' > "$WORK/factory.inc"

VER=$(sed -n 's/^set(PROJECT_VER "\(.*\)")$/\1/p' $ROOT/CMakeLists.txt)
${CC:-cc} -w -I stub -I "$WORK" -I $M -DCONFIG_BLE_MIDI_NAME='"BLE MIDI DEV0"' -DCONFIG_DEVICE_HOSTNAME='"tdisplay-s3"' \
    -DFW_VERSION="\"$VER\"" -o "$WORK/scenes" scenes.c "$WORK/display_sim.c"
mkdir -p "$WORK/ppm"
OUT_DIR="$WORK/ppm" "$WORK/scenes"
python3 topng.py "$WORK/ppm" $ROOT/docs/images
