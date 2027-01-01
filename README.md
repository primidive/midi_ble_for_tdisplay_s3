# BLE MIDI controller for the LilyGO T-Display S3

A battery-powered Bluetooth LE (or USB) MIDI controller built from a
[LilyGO T-Display S3](https://github.com/Xinyuan-LilyGO/T-Display-S3) and an
M5Stack CardKB2 keyboard. 16 keys each play a chord of up to 4 notes, with
their own MIDI channel, patch and velocity, arranged in 32 preset slots (one
per song). A built-in 32-step sequencer can play each button's chord or a
drum sound. Presets are plain text files on the board that you can edit on the
device or in a web browser.

<img src="docs/images/panel.jpg" alt="The controller: panel and inside the case" width="480">

**New to the controller? Read the [user guide](docs/USER_GUIDE.md)**, with
pictures of every screen.

![Performance mode](docs/images/20_perf_nav.png)

## Features

- **Bluetooth LE MIDI** – works with any BLE MIDI host (e.g. macOS, iOS/iPadOS);
  pairing is remembered across restarts and updates
- **USB MIDI** (optional, chosen at start-up) – a class-compliant USB MIDI
  device, no drivers needed
- **16 chord buttons**: up to 4 notes, MIDI channel, patch (program + bank) and
  velocity for each button
- **32 preset slots** with song titles, stored as text files on the board
- **32-step sequencer** (2 bars) per slot: steps that play on chosen repeats of an
  8-bar loop, auto-play, hold-to-play or press-to-toggle per button, gate length, drum notes on
  channel 10, sequencer velocity and a tempo for each song
- **Sync two boards' sequencers** over Wi-Fi (ESP-NOW): one leads, the others follow
- **Performance mode**: no editing except the pitch: transpose the whole slot (E, then the arrow keys)
- **Edit on the device** (values change in RAM; save to flash when you're happy)
  or **in a browser** at `http://tdisplay-s3.local/presets`
- **Wi-Fi firmware updates** (OTA) with automatic rollback if an update fails
- Battery level indicator with a charging estimate

## Hardware

| Part | Notes |
|---|---|
| LilyGO T-Display S3 | ESP32-S3, 16 MB flash, 320×170 display, two buttons (GPIO0, GPIO14) |
| M5Stack CardKB2 | Set to **UART mode** on the keyboard: **Fn + Sym + 2** (↑ + ↓ + → with caps) |
| Grove cable | CardKB2 → the T-Display's 4-pin connector, **GPIO43 / GPIO44** (configurable; either way round: the firmware finds the data line) |
| LiPo battery (optional) | Single cell, JST connector on the T-Display. Set its capacity in `main/user_config.h` |

## Building and flashing

Requires [ESP-IDF](https://docs.espressif.com/projects/esp-idf/) **v6.1** (target `esp32s3`).

1. **Wi-Fi details**: type your network name and password into
   `main/user_config.h` (2.4 GHz networks only; names are case-sensitive):

   ```c
   #define USER_WIFI_SSID      "YourNetwork"
   #define USER_WIFI_PASSWORD  "your-password"
   ```

   **Sharing your copy** (e.g. a fork on GitHub)? Leave them empty there and
   create `main/user_secrets.h` with the same two lines instead. That file is
   in `.gitignore`, so it never goes into git, and it overrides
   `user_config.h` when it exists. Either way the details are compiled into
   the firmware, so don't share built `.bin` files.

2. **Settings**: `main/user_config.h` also holds the battery capacity and charge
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

The keyboard can sit under printed button caps (see the
[photo](docs/images/panel.jpg)). Keys are listed below as **cap (CardKB2
key)**:

| Cap | Key | | Cap | Key |
|---|---|---|---|---|
| **E** | GPIO0 button | | **#** | A |
| **W** | GPIO14 button | | **<** / **>** | Q / 1 |
| **↑** / **↓** | Fn / Sym | | **←** / **→** | W / 2 |
| **▶** | Aa (caps) | | **1**–**16** | play keys (below) |

In edit mode, **< and ← swap roles, and so do > and →** (Q ↔ W, 1 ↔ 2; the
tables below show the edit-mode keys). Performance mode is the exception:
there < / > always change slot.

| Key | Navigate mode | Edit mode |
|---|---|---|
| **Play keys** (see below) | Play the button's chord (press = note on, release = note off) | Same; a held button is re-struck when its values change |
| **↑ / ↓** (Fn / Sym) | Move up / down | Value +1 / −1 |
| **← / →** (W / 2) | Move left / right | Move left / right between N1 and VEL (stops at either end) |
| **< / >** (Q / 1) | Previous / next slot (asks before discarding unsaved edits, see below) | Notes −12 / +12 (an octave); patch, channel, velocity −10 / +10 |
| **E** (GPIO0 button) | Enter edit mode | Leave edit mode (edits stay in RAM) |
| **W** (GPIO14 button) | Panic: all notes off | |
| **W** (GPIO14) hold 5 s | **Save the slot's edits to flash** | |
| **Del** | Switch between the table and the INFO screen | |
| **#** (A) | Note display: sharps (C#4) → flats (Db4) → numbers (61) | |
| **#** (A) hold 1 s | **Performance mode** on / off (see below) | |
| **▶** (Aa, caps) | **Sequencer play / stop** (from any screen) | |
| **Enter** | Sequencer sync: off → leader → follower (see [Syncing two boards](#syncing-two-boards)) | |

Play keys for buttons 1–16 on a bare CardKB2 (with caps, the keys are numbered 1–16):

```
 1:Space   2:L    3:P    4:0
 5:N       6:J    7:I    8:8
 9:V      10:G   11:Y   12:6
13:X      14:D   15:R   16:4
```

A `*` after the slot number means there are unsaved edits. Changing slot
with unsaved edits (in any mode; in performance mode an unsaved pitch change
alone is dropped without asking) first shows **"Edits will be discarded –
Press # to confirm"**: choose **Cancel** or **Continue** with the left /
right arrows (**← / →**), then press **#**. Cancel is selected
first. Editing a patch also
changes every button with the same channel and patch, since a MIDI channel
plays one patch at a time.

In navigate mode, moving **right of VEL** or **left of N1** opens the
sequencer screen (see below); moving past its other end brings you back.

### Performance mode

Hold **#** (A) for 1 second to enter performance mode, and hold it again to
leave. The screen keeps its top row (slot, tempo, repeat `n/4`, a yellow
`PERF` and the battery). Below it are the **song name** and the **pitch** on
the left and a 4×4 grid of the buttons on the right, laid out like this:

```
13 14 15 16
 9 10 11 12
 5  6  7  8
 1  2  3  4
```

Under the pitch, eight squares numbered `1 2 3 4 1 2 3 4` show the two bars of
the pattern; while the sequencer plays, the current beat is lit in green.

A square shows the button's sequencer mode (`A`, `H`, `T` or `O`; a green `T`
is switched on) if the button has any steps, and is blank otherwise. A held
button's square lights up.

Only the pitch can be edited in this mode: press **E** (GPIO0) to start
editing (`PERF` and a frame around the pitch turn red), then **↑ / ↓**
(Fn / Sym) move it +1 / −1 semitone; **E** again stops. **< / >** (Q / 1)
change slot, also while the sequencer plays (an unsaved pitch change is
dropped without asking or a pop-up). **← / →** and Del do nothing.
Hold **W** (GPIO14) for 5 s to save the transposed notes to flash.

- The pitch starts at 0 and goes from −48 to +48.
- It moves every note in the slot straight away, including held buttons and
  the sequencer's steps. Buttons on channel 10 (drums) and DR drum notes
  don't move. A note that would go past 21–108 is moved back by an octave.
- The change is in RAM only. Leaving performance mode or changing slot puts
  the notes back, unless you saved them with **W** (GPIO14) held 5 s. After a
  save, the saved notes become the new pitch 0.
- For the sequencer, buttons behave as on the sequencer screen: an `H` button
  plays its steps while held, a `T` button toggles, and neither plays a plain
  chord; an `O` button plays its chord. No sequencer setting (modes, steps, gate, tempo…) can be changed.
- Play / stop, sync and panic work as usual; Del does nothing.

## Sequencer

Each slot has a 32-step sequencer: two bars of 16th notes per button. The
sequencer screen has two pages. **Page 1** shows the 32 steps, grouped by
beat and labelled 1–4 in each bar:

```
 #  1    2    3    4     1    2    3    4
 1  +--- +--- +--- +---  +--- +--- +--- +---
 2  --+- --+- --+- --+-  --+- --+- --+- --+-
 3  8--- A--- +--- F---  8--- A--- +--- F---
```

**Page 2** shows each button's settings. Moving right past step 32 (or left
of N1 on the table) gets there:

```
 #   M   G%   DR  KIT   VEL
 1   A   25   36   26   100
 2   A   25    B    1   100
 3   H   50    B    1    80
```

| Column | Meaning | Edit (↑ / ↓) |
|---|---|---|
| Steps 1–32 | `+` play every time, `-` never, or a hex digit `0`–`F` (see below) | ↓: `-` → `+` → `F` → `E` … → `0`; ↑ goes back to `-` |
| **M** | `A` plays by itself while the sequencer runs; `H` plays only while the button is held; `T` a press switches it on / off (green `T` = on); `O` off: its steps never play and the button plays its chord when pressed, on every screen | ↓: `A` → `H` → `T` → `O`; ↑ goes back |
| **G%** | Gate: how much of each step the notes sound, 5–95 % | ±5 |
| **DR** | `B` = the button's chord, or a drum note 21–88 sent on channel 10 | B → 21 … 88, and back |
| **KIT** | Drum kit for the DR notes: 1 Standard, 2 Standard 2, 9 Room, 17 Power, 25 Electronic, 26 808/909, 27 Dance, 33 Jazz, 41 Brush, 49 Orchestral, 57 SFX. Grey (no effect) when DR is `B`. Before each drum note, channel 10 is switched to the button's kit if needed, so buttons can use different kits | 1 → 2 → 9 → 17 → 25 → 26 → 27 → 33 → 41 → 49 → 57, and back |
| **VEL** | Velocity of the sequencer's notes, 0–127 (separate from the button's VEL) | ±1 |

**Repeats (hex steps).** The 32 steps play 4 times in a loop, and the header
shows which time it is (`120BPM 2/4`). A hex digit chooses which of the 4
times the step plays, one bit per time: 8 = 1st, 4 = 2nd, 2 = 3rd, 1 = 4th.

| Step | Plays on |
|---|---|
| `+` or `F` | every time (1, 2, 3, 4) |
| `A` | 1st and 3rd |
| `5` | 2nd and 4th |
| `8` | 1st only |
| `1` | 4th only |
| `-` or `0` | never |

**Keys on the sequencer screen:**

| Key | Navigate mode | Edit mode |
|---|---|---|
| **↑ / ↓** (Fn / Sym) | Move up / down | Change the value (table above) |
| **← / →** (W / 2) | Move left / right: step 32 → page 2; past either end, back to the table. **Hold** to keep moving along the steps (stops at step 1 / 32) | Tempo −1 / +1 BPM (hold to repeat) |
| **< / >** (Q / 1) | Tempo −1 / +1 BPM (hold to repeat, 30–300) | Move left / right (same as ← / → in navigate mode) |
| **E** (GPIO0) | Enter / leave edit mode | |
| **▶** (Aa, caps) | Play / stop | |

- While the sequencer runs, a green ▶ shows in the header on every screen,
  and the current beat is highlighted on the sequencer screen.
- It keeps running when you go back to the table, and switching slots changes
  the pattern and tempo straight away.
- On the sequencer screen, an `H` button with steps is silent unless the
  sequencer is running. On the table screen every button always plays its chord.
- **Toggle (`T`) buttons:** on the sequencer screen, a press switches the
  button's steps on or off (it doesn't play its chord). While it's on, its
  number and its `T` show in green, and its steps play whenever the sequencer
  runs, on every screen, like an `A` button. Every `T` button starts off;
  whether it's on isn't saved. Stopping the sequencer leaves them as they
  are, ready for the next start; switching slots turns them all off. You can
  also switch them on or off while it's stopped.
- **Off (`O`) buttons:** the row is switched off. Its steps never play (they
  are kept, for when you choose another mode), and the button plays its chord
  when pressed on every screen, including the sequencer screen and
  performance mode.
- **W** (GPIO14, panic) stops the sequencer, silences all notes and turns all
  `T` buttons off.
- Steps, settings and tempo are part of the slot: save them by holding **W**
  (GPIO14) for 5 s, like any other edit.

### Syncing two boards

Two (or more) boards can play their sequencers in time over Wi-Fi (ESP-NOW,
board to board). Press **Enter** to cycle **Sync off → Leader → Follower** on each
board (remembered across restarts):

- **Leader** (orange `L` in the header): runs as normal and broadcasts its position
  and tempo on every step.
- **Follower** (`F`, green while it hears a leader, yellow when not): plays
  at the leader's tempo, locked to its steps, bars and 1–4 repeat count. When
  the leader starts or stops, the follower does too.
- On a follower, **▶** (caps) joins or leaves the leader's playback (it comes back
  in time); **W** (GPIO14) stops it until ▶ is pressed again. With no leader
  around, a follower works on its own.
- Both boards must be on the same Wi-Fi network (or at least the same
  channel). A follower keeps its Wi-Fi radio awake for timely messages, which
  uses a little more battery.

## USB MIDI

Normally the USB port is used for flashing and logs. To use it as a **USB MIDI
device** instead, **hold W (GPIO14) while the board starts** (power on, or press
RST while holding W). A "USB MIDI on" message confirms it.

- MIDI goes over **USB while a computer or other USB host is connected**, and
  over Bluetooth otherwise.
- The header's square shows **U** (green background when a USB host is
  connected), and the INFO screen shows a *USB MIDI* line.
- The board appears under its Bluetooth MIDI name (e.g. in Audio MIDI Setup on
  macOS).
- **It lasts until the next restart.** A normal start-up brings back USB
  flashing and logs; Wi-Fi updates (`./ota.sh`) work in either mode.

## Presets

Each slot is a text file (`slot01.txt` … `slot32.txt`) on a FAT partition in
the board's flash:

```
TITLE: My Song
BPM: 96
#      N1   N2   N3   N4  PAT   CH  VEL  SEQ                               M   G%  DR  KIT  SVEL
B1     60   64   67   20   18    1  100  +---+---+---+---+---+---+---+---  A   25   B    1   100
B2     36   20   20   20    1   10  110  +---8---+---A---+---8---+---A-+-+  A   25  36   26    90
...
B16    48   20   20   20   33    2   90
```

| Column | Meaning |
|---|---|
| `TITLE` | Song name shown at the top of the screen (up to 31 characters) |
| N1–N4 | Notes 21–108 (60 = middle C); 20 = no note |
| PAT | Patch 1–128 (129–271 = extra patches from the table in `main/midi_init.h`); 0 = none. Sound names for GeneralUser GS: [user guide, section 13](docs/USER_GUIDE.md#13-patch-numbers-with-generaluser-gs) |
| CH | MIDI channel 1–16 |
| VEL | Note velocity 0–127; 0 = silent |
| `BPM` | Sequencer tempo for this song, 30–300 (default 120) |
| SEQ | 32 steps of `+`, `-` or `0`–`F` (see [Sequencer](#sequencer)). An older 16-step pattern is accepted and played twice |
| M | `A` (auto, default), `H` (hold), `T` (toggle) or `O` (off) |
| G% | Gate 5–95 in steps of 5 (default 25) |
| DR | `B` (button's chord, default) or a drum note 21–88 on channel 10 |
| KIT | Drum kit for DR notes: 1, 2, 9, 17, 25, 26, 27, 33, 41, 49 or 57 (default 1). Files without it (DR followed by SVEL only) still load |
| SVEL | Sequencer velocity 0–127 (default 100) |

The sequencer columns are optional: a row can stop after VEL, or after any of
SEQ, M, G% or DR, and the rest take their defaults. KIT is only read when
SVEL follows it (a single number after DR is SVEL, as in older files). Lines starting with `#`
are comments. The files are created on first start-up from the defaults in
`main/midi_init.h` (button tables, `songTitles`, `slotBPM` and `seqStore`
tables for slots that use the sequencer).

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
| `main/app.c` | Key handling, editing, sequencer and MIDI output |
| `main/ble_midi.c` | Bluetooth LE MIDI service (NimBLE) |
| `main/usb_midi.c` | USB MIDI device (TinyUSB), when chosen at start-up |
| `main/sync.c` | Sequencer sync between boards (ESP-NOW) |
| `main/cardkb.c` | CardKB2 UART driver |
| `main/presets.c` | Slot files: reading, writing and checking |
| `main/ui.c`, `main/display.c` | Screen drawing |
| `main/web_presets.c`, `main/ota_server.c` | Preset editor and firmware update web pages |
| `main/battery.c` | Battery level and charging estimate |
| `main/wifi.c` | Wi-Fi and `tdisplay-s3.local` name |
| `main/midi_init.h` | Default presets (including sequencer data) and the extra patch table |
| `main/user_config.h` | User settings (Wi-Fi, battery); `main/user_secrets.h` (not in git) overrides the Wi-Fi details |
| `docs/USER_GUIDE.md`, `docs/images/` | User guide with screen pictures |
| `tools/screenshots/` | Renders the screen pictures from the real drawing code (see its README) |
| `partitions.csv` | Flash layout: two 4 MB firmware slots + 1 MB preset storage |

## License

[MIT](LICENSE)
