# BLE MIDI controller for the LilyGO T-Display S3

[![Views](https://hits.sh/github.com/primidive/midi_ble_for_tdisplay_s3.svg?label=views&color=1f4f8f)](https://hits.sh/github.com/primidive/midi_ble_for_tdisplay_s3/)

A battery-powered Bluetooth LE (or USB) MIDI controller built from a
[LilyGO T-Display S3](https://github.com/Xinyuan-LilyGO/T-Display-S3) and an
M5Stack CardKB2 keyboard. 16 keys each play a chord of up to 4 notes, with
their own MIDI channel, patch and velocity, arranged in 32 preset slots (one
per song). A built-in 32-step sequencer can play each button's chord or a
drum sound. Presets are plain text files on the board that you can edit on the
device or in a web browser.

<img src="docs/images/panel.jpg" alt="The controller: panel and inside the case" width="480">

**3D-printable enclosure:** [MIDI controller enclosure for
LilyGO T-Display S3 on Printables](https://www.printables.com/model/1990418-midi-controller-enclosure-for-lilygo-t-display-s3).

<img src="docs/images/materials.jpg" alt="The parts: 1. LilyGO T-Display S3, 2. Grove to Stemma QT cable, 3. CardKB2, 4. 3.7 V LiPo battery, 5. power switch" width="480">

More information about the build is on the
[Printables page](https://www.printables.com/model/1990418-midi-controller-enclosure-for-lilygo-t-display-s3).

**New to the controller? Read the [user guide](docs/USER_GUIDE.md)**, with
pictures of every screen.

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
- **Sync two boards' sequencers** board to board (ESP-NOW, no router needed): one leads, the others follow
- **Performance mode**: no editing except the pitch and tempo: transpose the whole slot or change the tempo (E, then the arrow keys)
- **Edit on the device** (values change in RAM; save to flash when you're happy)
  or **in a browser** at `http://tdisplay-s3.local/presets`
- **Wi-Fi setup on the board** with the keyboard: scan, pick a network, type the password
- **Wi-Fi firmware updates** (OTA) with automatic rollback if an update fails
- Battery level indicator with a charging estimate

## Hardware

| Part | Notes |
|---|---|
| LilyGO T-Display S3 | ESP32-S3, 16 MB flash, 320×170 display, two buttons (GPIO0, GPIO14) |
| M5Stack CardKB2 | Set to **UART mode** on the keyboard: **Fn + Sym + 2** (↑ + ↓ + → with caps) |
| Grove cable | CardKB2 → the T-Display's 4-pin connector, **GPIO43 / GPIO44** (configurable; either way round: the firmware finds the data line) |
| LiPo battery (optional) | Single cell, JST connector on the T-Display. Set its capacity in `main/user_config.h` |

### Bill of materials

Parts for one controller in the
[Printables enclosure](https://www.printables.com/model/1990418-midi-controller-enclosure-for-lilygo-t-display-s3),
with and without a battery. Prices as of January 1, 2027.

| Part | Part number | With battery | Without battery | Vendor |
|---|---|---:|---:|---|
| M5Stack CardKB2 | [2221-U215-ND](https://www.digikey.com/en/products/result?keywords=2221-U215-ND) | $9.95 | $9.95 | Digi-Key |
| Grove-to-STEMMA QT cable (also [on Amazon, 5 for about $12](https://www.amazon.com/dp/B0HCPKVQSS)) | [1528-4528-ND](https://www.digikey.com/en/products/result?keywords=1528-4528-ND) | $1.95 | $1.95 | Digi-Key |
| Power switch (also [on Amazon, 50 for about $7](https://www.amazon.com/dp/B0HQBGDK5K)) | [3870-ND](https://www.digikey.com/en/products/detail/adafruit-industries-llc/3870/9565772) | $0.95 | – | Digi-Key |
| Digi-Key tax and shipping | | $9.74 | $8.87 | Digi-Key |
| LilyGO T-Display S3 | [H577](https://lilygo.cc/en-us/products/t-display-s3?variant=42351558590645) (with pins) or [H569](https://lilygo.cc/en-us/products/t-display-s3?variant=42284559827125) (no pins) | $9.54 | $9.54 | LilyGO |
| LilyGO tax and shipping | | $7.50 | $7.50 | LilyGO |
| 3.7 V 3000 mAh LiPo battery, JST 1.25 | [B0H9GY4Y9X](https://www.amazon.com/dp/B0H9GY4Y9X) | $9.99 | – | ETWOWUP on Amazon |
| Amazon tax and shipping | | $0.97 | – | Amazon |
| 3D-printed enclosure (about 80 g of filament) | | $1.00 | $1.00 | |
| **Total** | | **$51.59** | **$38.81** | |

## Building and flashing

**No tools? Install from your browser:** open the
**[web installer](https://primidive.github.io/midi_ble_for_tdisplay_s3/install/)** in Chrome or Edge,
plug in the board and press *Install*. Then set up Wi-Fi on the board itself (INFO screen, then
**E**: choose the network and type the password) for updates over Wi-Fi and the web editor; sync
between boards works with or without it. Build it yourself as below to choose your own names or
build in your network. `tools/webflash/build.sh` rebuilds the installer's firmware.

Requires [ESP-IDF](https://docs.espressif.com/projects/esp-idf/) **v6.1** (target `esp32s3`).

1. **Wi-Fi details** (optional: a network can also be set up on the board,
   INFO screen then **E**, and that one takes priority): type your network
   name and password into `main/user_config.h` (2.4 GHz networks only; names
   are case-sensitive):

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
   (default 43/44, the board's connector), **OTA upload password** (firmware updates only) and default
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
[photo](docs/images/panel.jpg); the enclosure is
[on Printables](https://www.printables.com/model/1990418-midi-controller-enclosure-for-lilygo-t-display-s3)). Keys are listed below as **cap (CardKB2
key)**:

| Cap | Key | | Cap | Key |
|---|---|---|---|---|
| **E** | GPIO0 button | | **#** | A |
| **W** | GPIO14 button | | **<** / **>** | Q / 1 |
| **↑** / **↓** | Fn / Sym | | **←** / **→** | W / 2 |
| **▶** | Aa (caps) | | **1**–**16** | play keys (below) |

In table edit mode, **< and ← swap roles, and so do > and →** (Q ↔ W, 1 ↔ 2;
the tables below show the edit-mode keys). The sequencer screen and
performance mode don't swap: on the sequencer screen ← / → always move and
< / > change the tempo (edit mode only); in performance mode < / > always
change slot and ← / → change the tempo (while editing).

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
| **#** (A) | Note display: sharps (C#4) → flats (Db4) → numbers (61) | **Discard all unsaved edits** of the slot (asks first, see below) |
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
with unsaved edits (in any mode; in performance mode unsaved pitch or tempo
changes alone are dropped without asking) first shows **"Edits will be discarded –
Press # to confirm"**: choose **Cancel** or **Continue** with the left /
right arrows (**← / →**), then press **#**. Cancel is selected
first. In edit mode, **#** on its own discards all unsaved edits and
reloads the slot from flash, asking the same way first (in performance
mode, unsaved pitch and tempo changes alone are dropped at once). Editing a patch also
changes every button with the same channel and patch, since a MIDI channel
plays one patch at a time.

In navigate mode, moving **right of VEL** or **left of N1** opens the
sequencer screen (see below); moving past its other end brings you back.

![Moving between the screens](docs/images/navigation.svg)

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

![Performance mode while the sequencer plays](docs/images/20_perf_nav.png)

A square shows the button's sequencer mode (`A`, `H`, `T` or `O`; a green `T`
is switched on) if the button has any steps, and is blank otherwise. A held
button's square lights up.

Only the pitch and tempo can be edited in this mode: press **E** (GPIO0) to
start editing (`PERF` and a frame around the pitch turn red), then **↑ / ↓**
(Fn / Sym) move the pitch +1 / −1 semitone and **← / →** (W / 2) change the
tempo −1 / +1 BPM (hold to repeat); **E** again stops. **< / >** (Q / 1)
change slot, also while the sequencer plays (unsaved pitch and tempo changes
are dropped without asking or a pop-up). Del does nothing.
Hold **W** (GPIO14) for 5 s to save the transposed notes and tempo to flash.

- The pitch starts at 0 and goes from −48 to +48.
- It moves every note in the slot straight away, including held buttons and
  the sequencer's steps. Buttons on channel 10 (drums) and DR drum notes
  don't move. A note that would go past 21–108 is moved back by an octave.
- Pitch and tempo changes are in RAM only. Leaving performance mode or
  changing slot puts the notes and tempo back, unless you saved them with **W** (GPIO14) held 5 s. After a
  save, the saved notes become the new pitch 0.
- For the sequencer, buttons behave as on the sequencer screen: an `H` button
  plays its steps while held, a `T` button toggles, and neither plays a plain
  chord; an `O` button plays its chord. No other sequencer setting (modes, steps, gate…) can be changed.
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
| Steps 1–32 | `+` play every time, `-` never, or a hex digit `0`–`F` (see below) | ↑: `-` → `+` → `0` → `1` … `9` → `A` … `F`; ↓ goes back to `-` |
| **M** | `A` plays by itself while the sequencer runs; `H` plays only while the button is held; `T` a press switches it on / off (green `T` = on); `O` off: its steps never play and the button plays its chord when pressed, on every screen | ↓: `A` → `H` → `T` → `O`; ↑ goes back |
| **G%** | Gate: how much of each step the notes sound, 5–95 % | ±5 |
| **DR** | `B` = the button's chord, or a drum note 21–88 sent on channel 10 | B → 21 … 88, and back |
| **KIT** | Drum kit for the DR notes: 1 Standard, 2 Standard 2, 9 Room, 17 Power, 25 Electronic, 26 808/909, 27 Dance, 33 Jazz, 41 Brush, 49 Orchestral, 57 SFX. Grey (no effect) when DR is `B`. Before each drum note, channel 10 is switched to the button's kit if needed, so buttons can use different kits | 1 → 2 → 9 → 17 → 25 → 26 → 27 → 33 → 41 → 49 → 57, and back |
| **VEL** | Velocity of the sequencer's notes, 0–127 (separate from the button's VEL) | ±1 |

**Repeats (hex steps).** The 32 steps play 4 times in a loop, and the header
shows which time it is (`120BPM 2/4`). A hex digit chooses which of the 4
times the step plays, one bit per time: 8 = 1st, 4 = 2nd, 2 = 3rd, 1 = 4th.

| Step | 1st | 2nd | 3rd | 4th | Plays on |
|:-:|:-:|:-:|:-:|:-:|---|
| `+` | ● | ● | ● | ● | every repeat (same as `F`) |
| `-` | – | – | – | – | never (same as `0`) |
| `F` | ● | ● | ● | ● | every repeat |
| `E` | ● | ● | ● | – | 1st, 2nd and 3rd |
| `D` | ● | ● | – | ● | 1st, 2nd and 4th |
| `C` | ● | ● | – | – | 1st and 2nd |
| `B` | ● | – | ● | ● | 1st, 3rd and 4th |
| `A` | ● | – | ● | – | 1st and 3rd |
| `9` | ● | – | – | ● | 1st and 4th |
| `8` | ● | – | – | – | 1st only |
| `7` | – | ● | ● | ● | 2nd, 3rd and 4th |
| `6` | – | ● | ● | – | 2nd and 3rd |
| `5` | – | ● | – | ● | 2nd and 4th |
| `4` | – | ● | – | – | 2nd only |
| `3` | – | – | ● | ● | 3rd and 4th |
| `2` | – | – | ● | – | 3rd only |
| `1` | – | – | – | ● | 4th only |
| `0` | – | – | – | – | never |

**Keys on the sequencer screen:**

| Key | Navigate mode | Edit mode |
|---|---|---|
| **↑ / ↓** (Fn / Sym) | Move up / down | Change the value (table above) |
| **← / →** (W / 2) | Move left / right: step 32 → page 2; past either end, back to the table. **Hold** to keep moving along the steps (stops at step 1 / 32) | Same |
| **< / >** (Q / 1) | Nothing | Tempo −1 / +1 BPM (hold to repeat, 30–300) |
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

Two (or more) boards can play their sequencers in time over ESP-NOW (Wi-Fi
radio, board to board, no router needed). Press **Enter** to cycle **Sync off → Leader → Follower** on each
board (remembered across restarts):

- **Leader** (green `L` in the header): runs as normal and broadcasts its position
  and tempo on every step.
- **Follower** (`F`, green while it hears a leader, yellow when not): plays
  at the leader's tempo, locked to its steps, bars and 1–4 repeat count. When
  the leader starts or stops, the follower does too.
- On a follower, **▶** (caps) joins or leaves the leader's playback (it comes back
  in time); **W** (GPIO14) stops it until ▶ is pressed again. With no leader
  around, a follower works on its own.
- The boards must be set up the same way: all on the same Wi-Fi network, or
  all with none. A board that isn't on a network waits on its network's last
  channel (channel 1 if it never joined one), so boards set up at home still
  sync without the router. Switching sync on turns the radio on by itself. A
  follower keeps its radio awake for timely messages, which uses a little
  more battery.

### Playing together

Several players can each use their own controller, all connected over
Bluetooth to **one** receiver (a phone or tablet synth app, or a Bluetooth MIDI
receiver on a synth), which mixes everyone into one sound. Give each board its
own Bluetooth name (`idf.py menuconfig` → *Bluetooth MIDI name*) and each player
their own MIDI channel (the slot's **CH** column), so a multi-timbral app gives
every player a different instrument. One board leads and the others follow over
ESP-NOW to keep the sequencers in time; notes still travel over Bluetooth, and
only the timing goes over ESP-NOW. Whether all players are heard depends on the
receiver: some apps listen to only one Bluetooth MIDI device.

![Four controllers playing into one phone over Bluetooth, synced over ESP-NOW](docs/images/collaboration.svg)

## USB MIDI

Normally the USB port is used for flashing and logs. To use it as a **USB MIDI
device** instead, **hold W, the GPIO14 button on the T-Display board (not the W
key on the keyboard), while the board starts** (power on, or press RST while
holding it). A "USB MIDI on" message confirms it.

- MIDI goes over **USB while a computer or other USB host is connected**, and
  over Bluetooth otherwise.
- The header's square shows **U** (green background when a USB host is
  connected), and the INFO screen shows a *USB MIDI* line.
- The board appears under its Bluetooth MIDI name (e.g. in Audio MIDI Setup on
  macOS).
- **It lasts until the next restart.** A normal start-up brings back USB
  flashing and logs; Wi-Fi updates (`./ota.sh`) work in either mode.

## Connecting to a synthesizer

![Ways to connect the controller to a synthesizer](docs/images/connections.svg)

USB MIDI mode: hold **W (the GPIO14 button on the board, not the W key)**
while the board starts (see [USB MIDI](#usb-midi)).

1. **Phone / tablet over Bluetooth MIDI**: pair it in the synth app (e.g.
   **bs-16i** or **Koala**).
2. **Phone / tablet over USB** (USB MIDI mode): the phone needs USB OTG.
3. **PC / Mac over Bluetooth MIDI**: on a Mac, connect it in Audio MIDI
   Setup (MIDI Studio → Bluetooth); Windows needs an app or driver with BLE
   MIDI support.
4. **PC / Mac over USB** (USB MIDI mode), into music software such as
   GarageBand or Ableton Live.
5. **Synthesizer / ROMpler over Bluetooth** through a BLE MIDI receiver on its 5-pin
   MIDI In (e.g. CME WIDI Master).
6. **Synthesizer over USB** (USB MIDI mode): the synth needs a **USB host**
   port (USB-A, "USB to Device"); a USB-B computer port won't work.
7. **Synthesizer / ROMpler 5-pin MIDI In through a USB-host MIDI adapter** (USB MIDI
   mode); ordinary USB-MIDI cables expect a computer and won't work.

**Speakers must be wired:** Bluetooth speakers and headphones add too much
audio delay (often 150–300 ms) to play in time.

## Presets

Ready-made songs to copy into any slot are in [docs/slot_data](docs/slot_data/)
(one file per song; paste one into a slot in the web editor).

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
| PAT | Patch 1–128 (129–271 = extra patches from the table in `main/midi_init.h`); 0 = none. Sound names for GeneralUser GS: [user guide, section 14](docs/USER_GUIDE.md#14-patch-numbers-with-generaluser-gs) |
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

**Editing in a browser:** open `http://tdisplay-s3.local/presets` (the
*Editor* address on the INFO screen; where `.local` names don't work, use the
IP address from the Wi-Fi line, e.g. `192.168.4.155/presets`), choose a
slot, edit the text and press *Save to device* (no password needed: anyone on
the same network can edit the presets; firmware updates still need the OTA
password). Invalid files are rejected with the line and reason. From the command
line:

```sh
curl http://tdisplay-s3.local/presets/slot05.txt -o slot05.txt
curl -X PUT --data-binary @slot05.txt \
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

## Acknowledgements

- **GeneralUser GS** SoundFont by **S. Christian Collins**
  ([schristiancollins.com/generaluser](https://schristiancollins.com/generaluser.php)):
  the patch and drum kit names in the documentation come from it. The SoundFont
  itself is not included in this repository.
- **font8x8_basic** by **Daniel Hepper** (public domain): the screen font in
  `main/font8x8.h` is based on it.
- Built with Espressif's **[ESP-IDF](https://github.com/espressif/esp-idf)**
  (including the **NimBLE** Bluetooth stack), **[TinyUSB](https://github.com/hathach/tinyusb)**
  by Ha Thach, and Espressif's **esp_tinyusb** and **mdns** components. These are
  downloaded when building and are not part of this repository.
- The songs in the [songbook](docs/SONGBOOK.pdf) and in [docs/slot_data](docs/slot_data/)
  belong to their writers; the songbook names them on each song's page.
