# BLE MIDI controller for the LilyGO T-Display S3

A battery-powered Bluetooth LE MIDI controller built from a
[LilyGO T-Display S3](https://github.com/Xinyuan-LilyGO/T-Display-S3) and an
M5Stack CardKB2 keyboard. 16 keys each play a chord of up to 4 notes, with
their own MIDI channel, patch and velocity, arranged in 32 preset slots (one
per song). Presets are plain text files on the board that you can edit on the
device or in a web browser.

<!-- Add a photo of the controller here: ![Controller](docs/photo.jpg) -->

## Features

- **Bluetooth LE MIDI** – works with any BLE MIDI host (e.g. macOS, iOS/iPadOS);
  pairing is remembered across restarts and updates
- **16 chord buttons**: up to 4 notes, MIDI channel, patch (program + bank) and
  velocity for each button
- **32 preset slots** with song titles, stored as text files on the board
- **Edit on the device** (values change in RAM; save to flash when you're happy)
  or **in a browser** at `http://tdisplay-s3.local/presets`
- **Wi-Fi firmware updates** (OTA) with automatic rollback if an update fails
- Battery level indicator with a charging estimate

## Hardware

| Part | Notes |
|---|---|
| LilyGO T-Display S3 | ESP32-S3, 16 MB flash, 320×170 display, two buttons (GPIO0, GPIO14) |
| M5Stack CardKB2 | Set to **UART mode** on the keyboard: **Fn + Sym + 2** |
| Grove cable | CardKB2 → the T-Display's 4-pin connector, **GPIO43 / GPIO44** (configurable; either way round: the firmware finds the data line) |
| LiPo battery (optional) | Single cell, JST connector on the T-Display. Set its capacity in `main/user_config.h` |

## Building and flashing

Requires [ESP-IDF](https://docs.espressif.com/projects/esp-idf/) **v6.1** (target `esp32s3`).

1. **Wi-Fi details** are read from environment variables at build time, so they
   never end up in the source code or git. Add to `~/.zshrc` (or your shell's
   startup file):

   ```sh
   export WIFI_SSID='YourNetwork'
   export WIFI_PASSWORD='your-password'
   ```

2. **Settings**: `main/user_config.h` holds the battery capacity and charge
   current. Per-board settings are set with `idf.py menuconfig` → *Device
   network settings*: **Bluetooth MIDI name**, hostname, **CardKB2 pins**
   (default 43/44, the board's connector), **OTA upload password** and default
   bank. They're stored in the board's `sdkconfig`, which is not committed.

   For more than one board, give each its own settings file and build folder,
   e.g. `sdkconfig.dev1` / `build_dev1`:

   ```sh
   cp sdkconfig sdkconfig.dev1
   idf.py -B build_dev1 -D SDKCONFIG=sdkconfig.dev1 menuconfig   # new name, hostname, pins
   ```

3. **First flash over USB** (needed once, and whenever `partitions.csv` changes):

   ```sh
   idf.py set-target esp32s3     # first time only
   idf.py -p /dev/cu.usbmodem* flash monitor
   # another board: idf.py -B build_dev1 -D SDKCONFIG=sdkconfig.dev1 -p ... flash
   ```

4. **Later updates over Wi-Fi**:

   ```sh
   ./ota.sh                      # first board: sdkconfig, build/, its hostname
   ./ota.sh dev1                 # another board: sdkconfig.dev1, build_dev1/
   ./ota.sh dev1 192.168.1.50    # ... to a specific address
   ```

   You can also upload `build/midi_controller.bin` from the update page at
   `http://tdisplay-s3.local/`.

## Controls

| Key | Navigate mode | Edit mode |
|---|---|---|
| **Play keys** (see below) | Play the button's chord (press = note on, release = note off) | Same; a held button is re-struck when its values change |
| **Fn / Sym** | Move up / down | Value +10 / −10 (notes: ±1 octave) |
| **W / 2** | Move left / right | Value −1 / +1 |
| **Q / 1** | Previous / next slot (unsaved edits are discarded) | – |
| **GPIO0** button | Enter edit mode | Leave edit mode (edits stay in RAM) |
| **GPIO14** button | Panic: all notes off | |
| **GPIO14** hold 5 s | **Save the slot's edits to flash** | |
| **H** | Switch between the table and the INFO screen | |
| **A** | Note display: sharps (C#4) → flats (Db4) → numbers (61) | |

Play keys for buttons 1–16:

```
 1:Space   2:L    3:P    4:0
 5:N       6:J    7:I    8:8
 9:V      10:G   11:Y   12:6
13:X      14:D   15:R   16:4
```

A `*` after the slot number means there are unsaved edits. Editing a patch also
changes every button with the same channel and patch, since a MIDI channel
plays one patch at a time.

## Presets

Each slot is a text file (`slot01.txt` … `slot32.txt`) on a FAT partition in
the board's flash:

```
TITLE: My Song
#      N1   N2   N3   N4  PAT   CH  VEL
B1     60   64   67   20   18    1  100
B2     62   65   69   20   18    1  100
...
B16    48   20   20   20   33    2   90
```

| Column | Meaning |
|---|---|
| `TITLE` | Song name shown at the top of the screen (up to 31 characters) |
| N1–N4 | Notes 21–108 (60 = middle C); 20 = no note |
| PAT | Patch 1–128 (129+ = extra patches from the table in `main/midi_init.h`); 0 = none |
| CH | MIDI channel 1–16 |
| VEL | Note velocity 0–127; 0 = silent |

Lines starting with `#` are comments. The files are created on first start-up
from the defaults in `main/midi_init.h`.

**Editing in a browser:** open `http://tdisplay-s3.local/presets`, choose a
slot, edit the text and press *Save to device* (requires the OTA password if one
is set). Invalid files are rejected with the line and reason. From the command
line:

```sh
curl http://tdisplay-s3.local/presets/slot05.txt -o slot05.txt
curl -X PUT -H "X-OTA-Password: <password>" --data-binary @slot05.txt \
     http://tdisplay-s3.local/presets/slot05.txt
```

## Project layout

| File | Purpose |
|---|---|
| `main/app.c` | Key handling, editing and MIDI output |
| `main/ble_midi.c` | Bluetooth LE MIDI service (NimBLE) |
| `main/cardkb.c` | CardKB2 UART driver |
| `main/presets.c` | Slot files: reading, writing and checking |
| `main/ui.c`, `main/display.c` | Screen drawing |
| `main/web_presets.c`, `main/ota_server.c` | Preset editor and firmware update web pages |
| `main/battery.c` | Battery level and charging estimate |
| `main/wifi.c` | Wi-Fi and `tdisplay-s3.local` name |
| `main/midi_init.h` | Default presets and the extra patch table |
| `main/user_config.h` | User settings |
| `partitions.csv` | Flash layout: two 4 MB firmware slots + 1 MB preset storage |

## License

[MIT](LICENSE)
