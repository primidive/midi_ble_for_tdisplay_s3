# User guide

This guide shows how to play, edit and perform with the BLE MIDI controller
(a LilyGO T-Display S3 with an M5Stack CardKB2 keyboard under printed button
caps; see [the keys](#2-the-keys)). Every screen picture is an exact copy of
what the screen shows.

**Contents**

1. [Getting started](#1-getting-started)
2. [The keys](#2-the-keys)
3. [The top row of the screen](#3-the-top-row-of-the-screen)
4. [The button table](#4-the-button-table)
5. [Slots, saving and discarding](#5-slots-saving-and-discarding)
6. [The sequencer](#6-the-sequencer)
7. [Performance mode](#7-performance-mode)
8. [The INFO screen](#8-the-info-screen)
9. [Bluetooth and USB MIDI](#9-bluetooth-and-usb-midi)
10. [Syncing two boards](#10-syncing-two-boards)
11. [Playing together](#11-playing-together)
12. [Wi-Fi: setup, updates and the web editor](#12-wi-fi-setup-updates-and-the-web-editor)
13. [Quick reference](#13-quick-reference)
14. [Patch numbers with GeneralUser GS](#14-patch-numbers-with-generaluser-gs)
    ([drum sounds in each kit](#drum-sounds-in-each-kit))

---

## 1. Getting started

1. **Set the keyboard to UART mode** (once): press **↑ + ↓ + →** together
   (Fn + Sym + 2 on the CardKB2).
2. **Connect the keyboard** to the T-Display's 4-pin connector with the Grove
   cable. Either way round works.
3. **Switch on**: plug in USB, or switch on the battery. After a few seconds
   the button table appears.
4. **Connect over Bluetooth MIDI** from your computer, tablet or phone. The
   controller appears under its Bluetooth name (for example *BLE MIDI DEV0*).
   Connect Bluetooth from inside the music app. The square at the top
   of the screen turns light blue when connected. The pairing is remembered.
5. **Play**: each of the 16 numbered buttons plays a chord.

The controller has **32 slots**, one per song. Each slot holds the 16 buttons'
chords and sounds, a song title, a tempo and a sequencer pattern.

---

## 2. The keys

![The controller's panel, and inside the case](images/panel.jpg)

*Left: the panel with its button caps. Right: inside the case, the T-Display
S3 at the top and the CardKB2 keyboard below it, turned sideways so that its
right-hand column (Space, L, P, 0) becomes the bottom row of play buttons.*

The enclosure can be 3D-printed: see the
[MIDI controller enclosure for LilyGO T-Display S3](https://www.printables.com/model/1990418-midi-controller-enclosure-for-lilygo-t-display-s3) on Printables.

The keyboard's keys sit under printed button caps, so each key is named here
by its **cap**. The table gives the CardKB2 key under each cap, in case you
use a bare keyboard.

| Cap | CardKB2 key | What it does |
|---|---|---|
| **1**–**16** | see below | Play buttons 1–16: each plays a chord |
| **↑ / ↓** | Fn / Sym | Up / down |
| **← / →** | W / 2 | Left / right |
| **< / >** | Q / 1 | Previous / next slot (on the sequencer screen in edit mode: tempo) |
| **#** | A | Note names: sharps → flats → numbers. In edit mode: discard all edits. **Hold 1 s:** performance mode |
| **▶** | Aa (caps) | Sequencer play / stop |
| – | Enter | Sync: off → leader → follower (no cap) |
| – | Del | Switch between the button table and the INFO screen (no cap) |

### The two buttons on the board

| Cap | Board button | What it does |
|---|---|---|
| **E** | GPIO0 | **Edit** mode on / off |
| **W** | GPIO14 | **Panic**: stops the sequencer and silences every note. **Hold 5 s: write** (save) the slot's changes to flash |

The on-screen hints use the same names: arrows, **E:** and **#**.

> **Table edit mode swaps two pairs of keys.** While editing the table,
> **<** and **←** swap roles, and so do **>** and **→**. The sequencer screen
> and performance mode don't swap. The sections below say which key does what
> in each mode.

### Play buttons on a bare keyboard

The play caps are laid out 1–4 along the bottom row up to 13–16 at the top.
On a CardKB2 without caps, these are the keys for each button, laid out like
the 4×4 caps:

```
button:key, in the same 4x4 layout as the caps

  13:X    14:D    15:R    16:4
   9:V    10:G    11:Y    12:6
   5:N     6:J     7:I     8:8
   1:Space 2:L     3:P     4:0
```

On the keyboard itself (turned sideways in the case) each cap row is one
column of keys: 1–4 are the right-hand column (Space, L, P, 0), up to 13–16 on
the left (X, D, R, 4).

### Moving between the screens

The board starts on the note table. The arrows show which keys take you to
the other screens (in navigate mode):

![Moving between the note table, the next slot, the two sequencer pages, the INFO screen and performance mode](images/navigation.svg)

- **Sequencer:** **→** on the table's VEL column opens the steps page, and
  **←** on N1 opens the settings page. **→** at step 32 and **←** at M move
  between the two pages, and going past either end brings you back to the
  table.
- **Song slots:** **>** goes to the next slot and **<** to the previous one
  (with unsaved edits, it asks first).
- **INFO:** **Del** switches between the table and the INFO screen.
- **Performance mode:** hold **#** for 1 s from any screen, and hold it again
  to leave.

---

## 3. The top row of the screen

![The button table in navigate mode](images/01_table_nav.png)

From left to right:

| Part | Meaning |
|---|---|
| **S01** | Slot number (1–32). A small yellow **\*** after it means unsaved changes |
| **Square** | Bluetooth: grey = waiting, yellow = connecting, light blue = connected. A **U** in it = USB MIDI (green square: a computer is connected over USB) |
| **L / F** | Sync leader (orange **L**) or follower (**F**), only when sync is on |
| **▶** | Green triangle: the sequencer is playing |
| **Title** | The song title (on the sequencer screen and in performance mode: tempo and repeat, e.g. `236BPM 3/4`) |
| **NAV / EDIT / PERF** | Navigate mode, edit mode (red), performance mode (yellow; red while editing the pitch / tempo) |
| **Battery** | Charge level, or a lightning bolt while charging |

---

## 4. The button table

The main screen lists the 16 buttons, 8 at a time:

| Column | Meaning |
|---|---|
| **#** | Button number |
| **N1–N4** | The chord's notes (`--` = no note) |
| **PAT** | Patch (sound): 1–128, or 129–271 for extra patches. See the [patch list for GeneralUser GS](#14-patch-numbers-with-generaluser-gs) |
| **CH** | MIDI channel 1–16 (channel 10 is usually drums) |
| **VEL** | Velocity (loudness) 0–127 |

### Moving around (navigate mode)

The blue box is the selection. **↑ / ↓** move it up and down; going past
button 8 shows buttons 9–16:

![Buttons 9-16 with PAT selected](images/05_table_page2.png)

**← / →** move left and right. Moving right of VEL (or left of N1) opens the
[sequencer screen](#6-the-sequencer).

### Playing

The number of every button you're holding lights up yellow:

![Buttons 1 and 3 being played](images/03_table_playing.png)

### Note names

Press **#** to switch between sharps (C#4), flats (Db4) and MIDI note numbers
(60 = middle C):

![Notes shown as numbers](images/04_table_numbers.png)

### Editing

Press **E** for edit mode: the header shows **EDIT** and the selection turns
red. Changes are made in memory straight away, and the yellow **\*** shows
there are unsaved changes:

![Editing N3 of button 6](images/02_table_edit.png)

| Key (edit mode) | Change |
|---|---|
| **↑ / ↓** | Value +1 / −1 |
| **< / >** | Notes −12 / +12 (an octave); PAT, CH, VEL −10 / +10 |
| **← / →** | Move left / right between N1 and VEL |
| **E** | Back to navigate mode |

Holding a button while you edit it re-plays it with the new sound. Changing
a patch also changes every button with the same channel and patch, because a
MIDI channel plays one sound at a time. Below the lowest note (21), a note
becomes `--` (no note).

---

## 5. Slots, saving and discarding

**< / >** go to the previous / next slot (in navigate mode).

**Saving:** hold **W** for 5 seconds. The slot's changes are written to
flash and the **\*** disappears:

![Saved to flash](images/42_popup_saved.png)

**Changing slot with unsaved changes** asks first (except unsaved pitch and tempo
changes in [performance mode](#7-performance-mode), which are simply dropped). Choose with **←** (Cancel)
or **→** (Continue), then press **#**. Cancel is selected at first:

![Discard dialog with Cancel selected](images/40_confirm_cancel.png)

![Discard dialog with Continue selected](images/41_confirm_continue.png)

*Continue* drops the changes and switches slot.

**Discarding edits:** in edit mode (table, sequencer or performance mode),
press **#** to throw away every unsaved change to the slot and reload it from
flash. It asks first with the same dialog. In performance mode, unsaved pitch
and tempo changes alone are dropped straight away. Either way edit mode ends
and the pop-up below appears:

![Edits discarded](images/43_popup_discarded.png)

---

## 6. The sequencer

Each slot has a 32-step sequencer: 2 bars of 16th notes for each button. A
step plays the button's chord, or a drum sound. The 32 steps repeat 4 times
in a loop (8 bars), and each step can play on chosen repeats.

Press **▶** to start and stop it. It keeps playing on every screen (look for
the green ▶ in the top row).

### Steps page

Move right of VEL (or left of N1) in navigate mode. The beat being played is
highlighted, and the header shows the tempo and which of the 4 repeats is
playing:

![Sequencer steps while playing](images/10_seq_steps_playing.png)

A hex digit `0`–`F` picks which of the 4 repeats a step plays on, with one
bit each: 8 = 1st, 4 = 2nd, 2 = 3rd, 1 = 4th (● = plays).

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

A green button number means a toggle (`T`) button is switched on (see below).

### Settings page

Move right past step 32 for each button's settings:

![Sequencer settings](images/12_seq_settings.png)

| Column | Meaning |
|---|---|
| **M** | Mode: **A** (cyan) plays by itself; **H** (yellow) plays only while the button is held; **T** toggles: a press switches its steps on (green **T**) or off (grey **T**); **O** (light red) is off: the steps never play and the button plays its chord when pressed, as normal |
| **G%** | Gate: how much of each step the notes sound, 5–95 % |
| **DR** | **B** = the button's chord, or a drum note 21–88 sent on channel 10 |
| **KIT** | The drum kit DR notes play: 1 Standard, 2 Standard 2, 9 Room, 17 Power, 25 Electronic, 26 808/909, 27 Dance, 33 Jazz, 41 Brush, 49 Orchestral, 57 SFX. Grey when DR is **B** (no effect) |
| **VEL** | Velocity of the sequencer's notes |

On this screen, `H` and `T` buttons don't play their chord when pressed:
holding an `H` button lets its steps play, and pressing a `T` button switches
its steps on or off. `T` buttons stay on when the sequencer stops; changing
slot or panic switches them off. `O` buttons play their chord on every screen,
and keep their steps for when you switch them back to another mode.

**Different kits in one pattern.** Channel 10 plays one kit at a time, so
before each drum note the controller switches channel 10 to that button's
**KIT** if it isn't on it already. Notes already sounding keep their kit (on
most synths, including FluidSynth-based ones), so button 1 can play an
808/909 kick while button 2 plays a Standard snare. Buttons on channel 10
work the same way with their own **PAT**.

### Editing the sequencer

Press **E** to edit:

![Editing a step](images/11_seq_steps_edit.png)

![Editing a mode](images/13_seq_settings_edit.png)

![Choosing kit 26 (808/909) for button 1; buttons 6-8 use B, so their KIT is grey](images/14_seq_kit_edit.png)

| Key | Navigate mode | Edit mode |
|---|---|---|
| **↑ / ↓** | Up / down | Change the value: steps go `-` → `+` → `0` → `1` … `9` → `A` … `F` (up) and back (down); modes go `A` → `H` → `T` → `O` (down) and back; G% ±5; DR; KIT 1 → 2 → 9 → 17 → 25 → 26 → 27 → 33 → 41 → 49 → 57 (up) and back; VEL ±1 |
| **← / →** | Left / right (hold to keep moving); past either end, back to the table | Same |
| **< / >** | Nothing | Tempo −1 / +1 BPM (hold to repeat) |

The steps, settings and tempo are part of the slot: save them by holding
**W** for 5 s.

---

## 7. Performance mode

Performance mode is for playing live. Nothing can be changed by accident:
only the **pitch** (transpose) and the **tempo** can be edited, in memory,
and only after pressing **E**.

**Hold # for 1 second** to enter it, and again to leave:

![Performance mode pop-up](images/24_perf_popup.png)

![Performance mode while the sequencer plays](images/20_perf_nav.png)

- **Left:** the song title, the **pitch**, and 8 squares for the beats of the
  2 bars. The beat being played lights up green.
- **Right:** a 4×4 grid of the buttons, laid out like the play caps: 1–4
  along the bottom row up to 13–16 along the top. A button with sequencer
  steps shows its mode: `A`, `H`, `T` (green `T` = switched on) or `O` (off). A held
  button's square lights up.
- **Bottom:** what the keys do.

### Pitch and tempo

Press **E** to start editing: **PERF** and a frame around the pitch turn
red. Then **↑** or **↓** move the pitch up or down a semitone, and **←** or
**→** change the tempo by 1 BPM (hold to repeat), straight away. Press **E**
again when you're done:

![Editing the pitch: raised by 5 while button 6 is held](images/21_perf_pitch_edit.png)

The pitch (−48 to +48) moves every note of the slot at once, including held
buttons and the sequencer's notes. Buttons on channel 10 and drum notes don't
move. Pitch and tempo changes are in memory only: leaving performance mode or
changing slot puts the notes and tempo back, unless you saved them (hold **W**
for 5 s; the saved notes then become the new pitch 0).

### Keys in performance mode

| Key | What it does |
|---|---|
| **E** | Edit pitch / tempo on / off |
| **↑ / ↓** | While editing: pitch +1 / −1 semitone |
| **← / →** | While editing: tempo −1 / +1 BPM (hold to repeat) |
| **< / >** | Previous / next slot, also while the sequencer plays. Unsaved pitch and tempo changes are dropped without asking or a pop-up; other unsaved changes (made before entering performance mode) ask first |
| **1**–**16** | Play, as on the sequencer screen: `H` buttons play their steps while held, `T` buttons toggle, `A` and `O` buttons play their chord |
| **#** | While editing: discard the pitch / tempo changes (other unsaved edits ask first) |
| **#** held 1 s | Leave performance mode |
| **▶**, Enter, **W** | Play / stop, sync and panic / save, as usual |
| Del | Nothing |

---

## 8. The INFO screen

Press **Del** to switch between the button table and the INFO screen:

![The INFO screen](images/30_info.png)

It shows the firmware version, the song, the Bluetooth name and state, sync,
the Wi-Fi address, the address of the [web editor](#12-wi-fi-setup-updates-and-the-web-editor)
(for example `tdisplay-s3.local/presets`; type it into a browser on the same
network. If your phone or browser can't open `.local` names, as on many
Android phones, use the Wi-Fi line's IP address instead, e.g.
`192.168.4.155/presets`) and the keyboard, followed by a short key summary. A problem
(for example a slot file that couldn't be read, or Wi-Fi trouble) appears in
yellow below the keyboard line.

Press **E** on the INFO screen to open [Wi-Fi setup](#12-wi-fi-setup-updates-and-the-web-editor). Until a network
is set up, the Wi-Fi line reads *not set up: press GPIO0*; with Wi-Fi
switched off it reads *off*, with the sync channel if sync is on.

The key summary uses the keyboard and board names: Fn/Sym = ↑/↓, w/2 = ←/→,
q/1 = </>, a = #, Aa = ▶, GPIO0 = E and GPIO14 = W.

---

## 9. Bluetooth and USB MIDI

The square in the top row shows the Bluetooth state: grey while waiting for a
connection, yellow while connecting, light blue when connected:

![Waiting for a Bluetooth connection](images/45_ble_waiting.png)

![Bluetooth connecting](images/44_popup_ble_connecting.png)

**USB MIDI:** hold the **W** button (**GPIO14** on the T-Display board, *not*
the W key on the keyboard) while the board starts (power on, or press RST
while holding it). The square shows a **U**, green while a computer is connected.
MIDI then goes over USB while a computer is connected, and over Bluetooth
otherwise. A normal start goes back to Bluetooth only.

![USB MIDI connected](images/53_usb_midi.png)

### Connecting to a synthesizer

The controller sends MIDI only; the sound comes from a synth/sampler app on a phone or
tablet (for example **bs-16i** or **Koala**), a computer, or a synthesizer or
ROMpler (a sound module that plays sampled sounds, such as a rack unit). There are several ways to connect it:

![Ways to connect the controller to a synthesizer, each ending at a wired speaker](images/connections.svg)

1. **Phone or tablet over Bluetooth.** Pair the controller in the synth
   app's Bluetooth MIDI settings (on iOS, often under *Bluetooth MIDI
   devices*).
2. **Phone or tablet over USB.** Start the controller in USB MIDI mode (hold
   **W**, the GPIO14 button on the board, at start-up; see
   [USB MIDI](#9-bluetooth-and-usb-midi)). The phone must support USB OTG; a USB-C phone usually
   does.
3. **PC or Mac over Bluetooth.** On a Mac, connect it in *Audio MIDI
   Setup* (Window → Show MIDI Studio → Bluetooth). On Windows, use an app or
   driver with Bluetooth LE MIDI support. Then choose it as a MIDI input in
   your music software.
4. **PC or Mac over USB**, in USB MIDI mode. The controller shows up as a
   MIDI input in music software such as GarageBand or Ableton Live; play
   through the computer's headphone jack or a USB audio interface.
5. **Synthesizer / ROMpler over Bluetooth**, through a Bluetooth MIDI receiver such as
   the CME WIDI Master plugged into the synth's 5-pin MIDI In. The controller
   needs no cable. The receiver may need its app to connect to the
   controller the first time.
6. **Synthesizer over a USB cable**, in USB MIDI mode. The synth needs a
   **USB host** port (usually USB-A, often labelled *USB to Device*). The
   usual square USB-B port is for a computer and won't work.
7. **Synthesizer / ROMpler 5-pin MIDI In through a USB-to-MIDI adapter**, in USB MIDI
   mode. The adapter must be a **USB host** adapter: ordinary USB-MIDI cables
   expect a computer and won't work.

> **Speakers must be wired.** Bluetooth speakers and headphones add too much
> audio delay (often 150–300 ms) to play in time. Use a cable from the
> phone's headphone jack or USB-C audio, or from the synth's line or
> headphone output.

---

## 10. Syncing two boards

Two or more boards can play their sequencers in time over **ESP-NOW**, a
direct radio link between the boards. No router is needed: switching sync on
turns the radio on by itself. Press **Enter** on each board to choose **off →
leader → follower** (remembered after a restart).

The boards must be set up the same way: **all on the same Wi-Fi network, or
all with none**. A board that loses its network, or has Wi-Fi switched off,
stays on that network's channel, so boards set up at home still sync at a
gig without the router.

The **leader** shows an orange **L** and plays as normal:

![Sync leader](images/50_sync_leader.png)

A **follower** shows **F**: green while it hears the leader, yellow when it
doesn't. It plays at the leader's tempo, locked to its beats, bars and
repeats, and starts and stops with it:

![Sync follower playing along](images/51_sync_follower.png) ![Follower with no leader](images/52_sync_follower_no_leader.png)

- On a follower, **▶** leaves or rejoins the leader's playback, coming back
  in time.
- Only the timing is shared. Each board keeps its own slot, sounds, steps,
  toggles and pitch, so two boards can play different parts of a song.
- Use only one leader at a time.
- **F stays yellow?** Check that all the boards are set up the same way.

---

## 11. Playing together

Several people can play together, each on their own controller, all sending
to **one** Bluetooth receiver: a phone or tablet running a synth app, or a
Bluetooth MIDI receiver plugged into a synthesizer. Each controller has its
own Bluetooth connection to the receiver, and the receiver mixes everyone
into one sound. The boards can also keep their sequencers in time with each
other over **ESP-NOW**, a direct radio link between the boards.

![Four controllers playing into one phone over Bluetooth, with the leader keeping the followers in time over ESP-NOW](images/collaboration.svg)

**Setting up**

1. **Give every controller its own Bluetooth name**, e.g. "BLE MIDI P1" to
   "BLE MIDI P4", so you can tell them apart when you connect. Boards
   installed from the browser already have different names: the end of
   each board's address is added (e.g. "BLE MIDI A1B2"). When you build the
   firmware yourself, the name is set with `idf.py menuconfig` → *Bluetooth
   MIDI name*.
2. **Give each player their own MIDI channel.** Set the **CH** column of the
   slot each person plays (player 1 on channel 1, player 2 on channel 2, and
   so on). Each controller sends its own patch (**PAT**) on its channel, so
   with a multi-timbral app, such as bs-16i with its 16 parts, every player
   gets a different instrument. Players who share a channel share a sound.
3. **Connect each controller from inside the synth app** (or the receiver),
   one at a time. Each shows light blue when it's connected.
4. **Keep the sequencers in time (optional):** press **Enter** on one board
   until it shows an orange **L** (leader) and on the others until they show
   **F** (followers). See [Syncing two boards](#10-syncing-two-boards).

- Notes always travel over Bluetooth. ESP-NOW carries only the timing
  (tempo, beats, bars, start and stop), so each player still chooses their
  own slot, sounds and steps.
- The receiver sets how many controllers can connect simultaneously.
  Simultaneous connections have been tested successfully with 7 MIDI
  controller devices on an Android phone, but the real limit could be higher
  or lower, depending on the receiving device's Bluetooth chip. Some apps
  listen to only one Bluetooth MIDI device, so connect everyone and check
  that each player is heard. CME WIDI receivers can group several Bluetooth
  MIDI devices (see the receiver's manual).

  ![7 devices connected on an Android phone using bs-16i](images/android_7dev.png)

  *7 devices connected on an Android phone using bs-16i*

- Stay within a few metres of the receiver. All the controllers share the
  same radio band.
- The speakers must still be wired (see
  [Connecting to a synthesizer](#connecting-to-a-synthesizer)).

---

## 12. Wi-Fi: setup, updates and the web editor

### Setting up Wi-Fi

Press **Del** for the [INFO screen](#8-the-info-screen), then **E**
(GPIO0). The Wi-Fi setup screen opens:

![The Wi-Fi setup screen](images/62_wifi_setup.png)

**↑ / ↓** (Fn / Sym) move between the rows, **Enter** selects one, and
**Del** (or **E**) goes back to INFO.

| Row | What it does |
|---|---|
| Wi-Fi | **on** / **off**. Off stops the board joining or searching for a network (saves battery; sync still works). |
| Network | **Enter** scans and lists the networks nearby, strongest first (**open** = no password). **(type a name)** at the end is for a hidden network. |
| Password | The network's password. Choosing a network from the list takes you straight here. |
| OTA password | Optional. If set, firmware updates must give this password. |
| Connect | Saves everything and joins the network (also switches Wi-Fi on). |
| Forget Wi-Fi | Removes the saved network and OTA password (press Enter twice). |

**Typing** (the row turns red):

- Each key types its letter. **Aa** switches capitals on / off.
- **Sym** held, or tapped just before a key, types the symbol printed on
  that key (e.g. Sym + q = `~`).
- **Del** erases, **Enter** accepts, **E** cancels.
- Passwords show as `*`, except the last character typed. The right-hand
  corner shows **abc**, **ABC** or **sym**.

![Choosing a network](images/63_wifi_networks.png) ![Typing a password](images/64_wifi_typing.png)

After **Connect**, the Wi-Fi line shows *Joining …*, then the board's IP
address. If it can't join, the line below says why (e.g. *wrong password?*)
and it keeps trying until it joins or Wi-Fi is switched off.

- **2.4 GHz** networks only; names and passwords are case-sensitive. The
  settings stay through firmware updates (an erasing browser install clears
  them).
- Building the firmware yourself: a network set up on the board is used in
  place of the one in `main/user_secrets.h`, and **Forget Wi-Fi** goes back
  to the built-in one.

### Updates and the web editor

**Firmware updates** arrive over Wi-Fi. The screen shows the progress, and
the board restarts by itself when it's done. If an OTA password is set, the
update page asks for it. If the new firmware can't connect to Wi-Fi, the
board goes back to the previous version automatically.

**Editing slots in a browser:** open the *Editor* address shown on the
[INFO screen](#8-the-info-screen) (for example `tdisplay-s3.local/presets`,
or the board's IP address followed by `/presets`),
choose a slot, edit its text and press *Save to device*. No password is
needed. The board loads the new version straight away. The file format is described in the
[README](../README.md#presets).

![Firmware update in progress](images/60_ota_progress.png) ![The web editor with slot 3 (Wonderwall) loaded](images/61_web_editor.png)

---

## 13. Quick reference

| Cap (key) | Navigate | Edit (**E**) | Performance mode |
|---|---|---|---|
| **1**–**16** | Play chords | Play (re-plays while editing that button) | Play (sequencer-screen rules) |
| **↑ / ↓** (Fn / Sym) | Up / down | Value +1 / −1 | Editing: pitch +1 / −1 |
| **← / →** (W / 2) | Left / right | Move (table: between columns) | Editing: tempo ∓1 |
| **< / >** (Q / 1) | Slot ∓1 (sequencer screen: nothing) | Table: notes ∓12, others ∓10. Sequencer: tempo ∓1 | Slot ∓1 |
| **#** (A) | Note names | Discard all edits (asks first) | Editing: discard edits |
| **#** held 1 s | Performance mode | Performance mode | Leave performance mode |
| **▶** (Aa) | Sequencer play / stop | Same | Same |
| Enter | Sync off / leader / follower | Same | Same |
| Del | Table ↔ INFO | Table ↔ INFO | – |
| **E** (GPIO0) | Edit mode (INFO: Wi-Fi setup) | Navigate mode | Edit pitch / tempo on / off |
| **W** (GPIO14) | Panic | Panic | Panic |
| **W** held 5 s | Save | Save | Save |

---

## 14. Patch numbers with GeneralUser GS

This lists the sound each **PAT** number plays with the SoundFont
**GeneralUser GS SoftSynth v1.44** (`GeneralUser GS SoftSynth v1.44.sf2`),
for example in a FluidSynth-based synth app.
GeneralUser GS is by **S. Christian Collins**
([schristiancollins.com](https://schristiancollins.com/generaluser.php)).
All of it is also on one
**[printable landscape page (PDF)](patches_generaluser_gs.pdf)**.

**Patches 1–128** are the 128 General MIDI sounds (program 1–128). The
controller sends them with bank 81 (the board setting *Bank select MSB*,
chosen for a Roland instrument). GeneralUser GS has no bank 81, so
FluidSynth-based synths play bank 0, the sounds below. Set the bank to 0
(`idf.py menuconfig` → *MIDI controller settings*) to ask for them directly.

| PAT | Sound | PAT | Sound | PAT | Sound | PAT | Sound |
|---|---|---|---|---|---|---|---|
| 1 | Stereo Grand | 33 | Acoustic Bass | 65 | Soprano Sax | 97 | Ice Rain |
| 2 | Bright Grand | 34 | Finger Bass | 66 | Alto Sax | 98 | Soundtrack |
| 3 | Electric Grand | 35 | Pick Bass | 67 | Tenor Sax | 99 | Crystal |
| 4 | Honky-Tonk | 36 | Fretless Bass | 68 | Baritone Sax | 100 | Atmosphere |
| 5 | Tine Electric Piano | 37 | Slap Bass 1 | 69 | Oboe | 101 | Brightness |
| 6 | FM Electric Piano | 38 | Slap Bass 2 | 70 | English Horn | 102 | Goblin |
| 7 | Harpsichord | 39 | Synth Bass 1 | 71 | Bassoon | 103 | Echo Drops |
| 8 | Clavinet | 40 | Synth Bass 2 | 72 | Clarinet | 104 | Star Theme |
| 9 | Celeste | 41 | Violin | 73 | Piccolo | 105 | Sitar |
| 10 | Glockenspiel | 42 | Viola | 74 | Flute | 106 | Banjo |
| 11 | Music Box | 43 | Cello | 75 | Recorder | 107 | Shamisen |
| 12 | Vibraphone | 44 | Double Bass | 76 | Pan Flute | 108 | Koto |
| 13 | Marimba | 45 | Stereo Strings Trem | 77 | Bottle Blow | 109 | Kalimba |
| 14 | Xylophone | 46 | Pizzicato Strings | 78 | Shakuhachi | 110 | Bagpipes |
| 15 | Tubular Bells | 47 | Orchestral Harp | 79 | Irish Tin Whistle | 111 | Fiddle |
| 16 | Dulcimer | 48 | Timpani | 80 | Ocarina | 112 | Shenai |
| 17 | Tonewheel Organ | 49 | Stereo Strings Fast | 81 | Square Lead | 113 | Tinker Bell |
| 18 | Percussive Organ | 50 | Stereo Strings Slow | 82 | Saw Lead | 114 | Agogo |
| 19 | Rock Organ | 51 | Synth Strings 1 | 83 | Synth Calliope | 115 | Steel Drums |
| 20 | Pipe Organ | 52 | Synth Strings 2 | 84 | Chiffer Lead | 116 | Wood Block |
| 21 | Reed Organ | 53 | Concert Choir | 85 | Charang | 117 | Taiko Drum |
| 22 | Accordian | 54 | Voice Oohs | 86 | Solo Vox | 118 | Melodic Tom |
| 23 | Harmonica | 55 | Synth Voice | 87 | 5th Saw Wave | 119 | Synth Drum |
| 24 | Bandoneon | 56 | Orchestra Hit | 88 | Bass & Lead | 120 | Reverse Cymbal |
| 25 | Nylon Guitar | 57 | Trumpet | 89 | Fantasia | 121 | Fret Noise |
| 26 | Steel Guitar | 58 | Trombone | 90 | Warm Pad | 122 | Breath Noise |
| 27 | Jazz Guitar | 59 | Tuba | 91 | Polysynth | 123 | Seashore |
| 28 | Clean Guitar | 60 | Muted Trumpet | 92 | Space Voice | 124 | Birds |
| 29 | Muted Guitar | 61 | French Horns | 93 | Bowed Glass | 125 | Telephone 1 |
| 30 | Overdrive Guitar | 62 | Brass Section | 94 | Metal Pad | 126 | Helicopter |
| 31 | Distortion Guitar | 63 | Synth Brass 1 | 95 | Halo Pad | 127 | Applause |
| 32 | Guitar Harmonics | 64 | Synth Brass 2 | 96 | Sweep Pad | 128 | Gun Shot |

**Patches 129–271** come from the extra-patch table (`patch_array` in
`main/midi_init.h`): each is a program and bank. Together with patches
1–128 and the drum kits below, they reach all 275 presets in GeneralUser GS.
PAT 261–271 are the drum kits again (bank 120), for playing a drum kit on
any channel, not just 10. A † means GeneralUser GS has no sound at that
bank, so the synth falls back to the bank-0 sound of the same program,
shown here.

| PAT | Bank | Prog | Sound | PAT | Bank | Prog | Sound |
|---|---|---|---|---|---|---|---|
| 129 | 1 | 39 | Synth Bass 101 | 201 | 8 | 63 | Synth Brass 3 |
| 130 | 1 | 45 | Mono Strings Trem | 202 | 8 | 64 | Synth Brass 4 |
| 131 | 1 | 49 | Mono Strings Fast | 203 | 8 | 81 | Sine Wave |
| 132 | 1 | 50 | Mono Strings Slow | 204 | 8 | 82 | Doctor Solo |
| 133 | 1 | 53 | Concert Choir † | 205 | 8 | 108 | Taisho Koto |
| 134 | 1 | 58 | Trombone 2 | 206 | 8 | 116 | Castanets |
| 135 | 1 | 61 | Solo French Horn | 207 | 8 | 117 | Concert Bass Drum |
| 136 | 1 | 62 | Brass Section † | 208 | 8 | 118 | Melodic Tom 2 |
| 137 | 1 | 81 | Square Wave | 209 | 8 | 119 | 808 Tom |
| 138 | 1 | 82 | Saw Wave | 210 | 8 | 126 | Starship |
| 139 | 1 | 99 | Synth Mallet | 211 | 9 | 15 | Carillon |
| 140 | 1 | 121 | Cut Noise | 212 | 9 | 126 | Burst Noise |
| 141 | 1 | 122 | Fl. Key Click | 213 | 11 | 1 | Piano & Str.-Fade |
| 142 | 1 | 123 | Rain | 214 | 11 | 2 | Piano & Str.-Sus |
| 143 | 1 | 124 | Dog | 215 | 11 | 5 | Tine & FM EPs |
| 144 | 1 | 125 | Telephone 2 | 216 | 11 | 6 | Piano & FM EP |
| 145 | 1 | 126 | Car-Engine | 217 | 11 | 9 | Tinkling Bells |
| 146 | 1 | 127 | Laughing | 218 | 11 | 15 | Bell Tower |
| 147 | 1 | 128 | Machine Gun | 219 | 11 | 39 | Techno Bass |
| 148 | 2 | 45 | Stereo Strings Trem † | 220 | 11 | 40 | Pulse Bass |
| 149 | 2 | 49 | Stereo Strings Fast † | 221 | 11 | 50 | Stereo Strings Velo |
| 150 | 2 | 50 | Stereo Strings Slow † | 222 | 11 | 51 | Synth Strings 4 |
| 151 | 2 | 103 | Echo Pan | 223 | 11 | 52 | Synth Strings 5 |
| 152 | 2 | 121 | String Slap | 224 | 11 | 62 | Brass Section 3 |
| 153 | 2 | 123 | Thunder | 225 | 11 | 79 | Whistlin' |
| 154 | 2 | 124 | Horse Gallop | 226 | 11 | 82 | Sawtooth Stab |
| 155 | 2 | 125 | Door Creaking | 227 | 11 | 88 | Doctor's Solo |
| 156 | 2 | 126 | Car-Stop | 228 | 11 | 89 | Harpsi Pad |
| 157 | 2 | 127 | Scream | 229 | 11 | 90 | Solar Wind |
| 158 | 2 | 128 | Lasergun | 230 | 11 | 97 | Mystery Pad |
| 159 | 3 | 123 | Howling Winds | 231 | 11 | 99 | Synth Chime |
| 160 | 3 | 124 | Bird 2 | 232 | 11 | 101 | Bright Saw Stack |
| 161 | 3 | 125 | Door | 233 | 11 | 120 | Cymbal Crash |
| 162 | 3 | 126 | Car-Pass | 234 | 11 | 122 | Filter Snap |
| 163 | 3 | 127 | Punch | 235 | 11 | 128 | Interference |
| 164 | 3 | 128 | Explosion | 236 | 12 | 1 | Bell Piano |
| 165 | 4 | 123 | Stream | 237 | 12 | 5 | Bell Tine EP |
| 166 | 4 | 124 | Scratch | 238 | 12 | 11 | Christmas Bells |
| 167 | 4 | 126 | Car-Crash | 239 | 12 | 28 | Clean Guitar 2 |
| 168 | 4 | 127 | Heart Beat | 240 | 12 | 29 | Muted Guitar † |
| 169 | 5 | 123 | Bubbles | 241 | 12 | 49 | Full Orchestra |
| 170 | 5 | 125 | Windchime | 242 | 12 | 50 | Mono Strings Velo |
| 171 | 5 | 126 | Siren | 243 | 12 | 81 | Square Lead 2 |
| 172 | 5 | 127 | Footsteps | 244 | 12 | 82 | Saw Lead 2 |
| 173 | 6 | 126 | Train | 245 | 12 | 89 | Fantasia 2 |
| 174 | 7 | 126 | Jet Plane | 246 | 12 | 90 | Solar Wind 2 |
| 175 | 8 | 1 | Stereo Grand Wet | 247 | 12 | 120 | Tambourine |
| 176 | 8 | 2 | Bright Grand Wet | 248 | 12 | 123 | White Noise Wave |
| 177 | 8 | 3 | Electric Grand Wet | 249 | 12 | 128 | Shooting Star |
| 178 | 8 | 4 | Honky-Tonk Wet | 250 | 13 | 49 | Woodwind Choir |
| 179 | 8 | 5 | Chorused Tine EP | 251 | 13 | 50 | Stereo Strings Slow † |
| 180 | 8 | 6 | Chorused FM EP | 252 | 13 | 81 | Square Lead 3 |
| 181 | 8 | 7 | Coupled Harpsichord | 253 | 13 | 82 | Saw Lead 3 |
| 182 | 8 | 12 | Vibraphone Wet | 254 | 13 | 89 | Night Vision |
| 183 | 8 | 13 | Marimba Wet | 255 | 16 | 1 | Stereo Grand Dry |
| 184 | 8 | 15 | Church Bells | 256 | 16 | 5 | Tine EP Wet |
| 185 | 8 | 17 | Detuned Hammond | 257 | 16 | 6 | FM EP Wet |
| 186 | 8 | 18 | Detuned Perc. Organ | 258 | 16 | 7 | Harpsichord Wet |
| 187 | 8 | 20 | Pipe Organ 2 | 259 | 16 | 26 | Mandolin |
| 188 | 8 | 22 | Italian Accordian | 260 | 12 | 39 | Mean Saw Bass |
| 189 | 8 | 25 | Ukulele | 261 | 120 | 1 | Standard Drums |
| 190 | 8 | 26 | 12-String Guitar | 262 | 120 | 2 | Standard Drums 2 |
| 191 | 8 | 27 | Hawaiian Guitar | 263 | 120 | 9 | Room Drums |
| 192 | 8 | 28 | Chorused Clean Gt. | 264 | 120 | 17 | Power Drums |
| 193 | 8 | 29 | Funk Guitar | 265 | 120 | 25 | Electronic Drums |
| 194 | 8 | 31 | Feedback Guitar | 266 | 120 | 26 | 808/909 Drums |
| 195 | 8 | 32 | Guitar Feedback | 267 | 120 | 27 | Dance Drums |
| 196 | 8 | 39 | Synth Bass 3 | 268 | 120 | 33 | Jazz Drums |
| 197 | 8 | 40 | Synth Bass 4 | 269 | 120 | 41 | Brush Drums |
| 198 | 8 | 49 | Orchestra Pad | 270 | 120 | 49 | Orchestral Perc. |
| 199 | 8 | 51 | Synth Strings 3 | 271 | 120 | 57 | SFX Kit |
| 200 | 8 | 62 | Brass Section 2 |  |  |  |  |

**Drum kits.** On MIDI channel 10, PAT chooses the drum kit (each drum
sound is then a note number). Other numbers play the Standard kit:

| PAT | Kit | PAT | Kit |
|---|---|---|---|
| 1 | Standard | 27 | Dance |
| 2 | Standard 2 | 33 | Jazz |
| 9 | Room | 41 | Brush |
| 17 | Power | 49 | Orchestral |
| 25 | Electronic | 57 | SFX |
| 26 | 808/909 |  |  |

### Drum sounds in each kit

On channel 10, each note number plays a different drum. With GeneralUser GS
these are the sounds (the names are the SoundFont's own), shown by MIDI note
number and by note name as the controller shows it (60 = C4). Use these numbers
in N1–N4 for a button on channel 10, or in the sequencer's **DR** column (21–88).
The same kits as PAT 261–271, for use on any channel, have the same sounds.

**All kits side by side**, by MIDI note. Each column is a kit, with its PAT
number in brackets; *GM name* is the standard General MIDI name for that note,
– means the kit has no sound there, and a **bold** sound is found only in that
kit (highlighted in yellow in the PDF). The table is wide: scroll sideways, or
open the **[printable landscape version (PDF)](drum_kits_generaluser_gs.pdf)**.

| Note | Name | GM name | Standard (1) | Standard 2 (2) | Room (9) | Power (17) | Electronic (25) | 808/909 (26) | Dance (27) | Jazz (33) | Brush (41) | Orchestral (49) | SFX (57) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 21 | A0 |  | – | – | – | – | WhiteNoiseWave | WhiteNoiseWave | WhiteNoiseWave | – | – | – | – |
| 23 | B0 |  | – | – | – | – | FilterSnap | FilterSnap | FilterSnap | – | – | – | – |
| 24 | C1 |  | – | – | – | – | WhiteNoiseWave | WhiteNoiseWave | WhiteNoiseWave | – | – | – | – |
| 27 | D#1 | High Q | Filter Snap | Filter Snap | Filter Snap | Filter Snap | Filter Snap | Filter Snap | Filter Snap | Filter Snap | Filter Snap | Hi-Hat Closed Hard | – |
| 28 | E1 | Slap | Slap | Slap | Slap | Slap | Slap | Slap | Slap | Slap | Slap | Hi-Hat Pedal | – |
| 29 | F1 | Scratch Push | Scratch Push | Scratch Push | Scratch Push | Scratch Push | Scratch Push | **TR-909 Scratch Pull** | Scratch Push | Scratch Push | Scratch Push | Hi-Hat Open | – |
| 30 | F#1 | Scratch Pull | Scratch Pull | Scratch Pull | Scratch Pull | Scratch Pull | Scratch Pull | **TR-909 Scratch Push** | Scratch Pull | Scratch Pull | Scratch Pull | Ride Cymbal | – |
| 31 | G1 | Sticks | Sticks | Sticks | Sticks | Sticks | Sticks | Sticks | Sticks | Sticks | Sticks | Sticks | – |
| 32 | G#1 | Square Click | Square Click | Square Click | Square Click | Square Click | Square Click | Square Click | Square Click | Square Click | Square Click | Square Click | – |
| 33 | A1 | Metronome Click | TR-808 Click | TR-808 Click | TR-808 Click | TR-808 Click | TR-808 Click | TR-808 Click | TR-808 Click | TR-808 Click | TR-808 Click | TR-808 Click | – |
| 34 | A#1 | Metronome Bell | TR-808 Click | TR-808 Click | TR-808 Click | TR-808 Click | TR-808 Click | TR-808 Click | TR-808 Click | TR-808 Click | TR-808 Click | TR-808 Click | – |
| 35 | B1 | Acoustic Bass Drum | Standard Kick 2 | Standard Kick 2 | Standard Kick 2 | **Power Kick** | Standard Kick 2 | **TR-808 Kick** | Standard Kick 2 | Standard Kick 2 | Standard Kick 2 | Standard Kick 2 | – |
| 36 | C2 | Bass Drum 1 | **Standard Kick 3** | **Standard Kick 1** | **Room Kick** | **Gated Kick** | **Electronic Kick** | TR-909 Kick | TR-909 Kick | Jazz Bass Drum | Jazz Bass Drum | **Taiko Drum** | – |
| 37 | C#2 | Side Stick | Jazz Rim Shot | Jazz Rim Shot | Jazz Rim Shot | Jazz Rim Shot | Jazz Rim Shot | TR-808 Click | Jazz Rim Shot | Jazz Rim Shot | Jazz Rim Shot | **Rim Shot** | – |
| 38 | D2 | Acoustic Snare | **Standard Snare 1** | Standard Snare 4 | **Room Snare** | **Power Snare 1** | **Electric Snare** | **TR-808 Snare** | **Dance Snare** | **Jazz Snare Soft 1** | Brush Snare | Standard Snare 4 | – |
| 39 | D#2 | Hand Clap | Hand Clap | Hand Clap | Hand Clap | Hand Clap | Synth Hand Clap | **TR-808 Clap** | Synth Hand Clap | Hand Clap | Brush Snare | Castanets | Filter Snap |
| 40 | E2 | Electric Snare | Standard Snare 3 | Standard Snare 3 | Power Snare 2 | Power Snare 2 | Power Snare 2 | TR-909 Snare 2 | TR-909 Snare 2 | Brush Snare | **Brush Swirl** | Standard Snare 4 | Slap |
| 41 | F2 | Low Floor Tom | Standard Tom 5 | Standard Tom 5 | Room Tom 1 | Room Tom 1 | Electric Tom | **Sine-93.75Hz** | Electric Tom | Standard Tom 5 | **Brushed Tom** | **Timpani Hard** | Scratch Push |
| 42 | F#2 | Closed Hi-Hat | Hi-Hat Closed Hard | Hi-Hat Closed Hard | Hi-Hat Closed Hard | Hi-Hat Closed Hard | Hi-Hat Closed Hard | **TR-808 Hat 1** | Hi-Hat Closed Hard | Hi-Hat Closed Hard | Hi-Hat Closed Hard | **Timpani Hard** | Scratch Pull |
| 43 | G2 | High Floor Tom | Standard Tom 5 | Standard Tom 5 | Room Tom 1 | Room Tom 1 | Electric Tom | **Sine-93.75Hz** | Electric Tom | Standard Tom 5 | **Brushed Tom** | **Timpani Hard** | Sticks |
| 44 | G#2 | Pedal Hi-Hat | Hi-Hat Pedal | Hi-Hat Pedal | Hi-Hat Pedal | Hi-Hat Pedal | Hi-Hat Pedal | **TR-808 Hat 2** | Hi-Hat Pedal | Hi-Hat Pedal | Hi-Hat Pedal | **Timpani Hard** | Square Click |
| 45 | A2 | Low Tom | Standard Tom 4 | Standard Tom 4 | Room Tom 1 | Room Tom 1 | Electric Tom | **Sine-187.5Hz** | Electric Tom | Standard Tom 4 | **Brushed Tom** | **Timpani Hard** | TR-808 Click |
| 46 | A#2 | Open Hi-Hat | Hi-Hat Open | Hi-Hat Open | Hi-Hat Open | Hi-Hat Open | TR-808 Hat 3 | TR-808 Hat 3 | TR-808 Hat 3 | Hi-Hat Open | Hi-Hat Open | **Timpani Hard** | TR-808 Click |
| 47 | B2 | Low-Mid Tom | Standard Tom 3 | Standard Tom 3 | Room Tom 2 | Room Tom 2 | Electric Tom | **Sine-187.5Hz** | Electric Tom | Standard Tom 3 | **Brushed Tom** | **Timpani Hard** | **Fret Slide** |
| 48 | C3 | Hi-Mid Tom | Standard Tom 2 | Standard Tom 2 | Room Tom 2 | Room Tom 2 | Electric Tom | **Sine-187.5Hz** | Electric Tom | Standard Tom 2 | **Brushed Tom** | **Timpani Hard** | **Gtr Cut Up** |
| 49 | C#3 | Crash Cymbal 1 | Crash Cymbal | Crash Cymbal | Crash Cymbal | Crash Cymbal | Crash Cymbal | **TR-808 Cymbal** | Crash Cymbal | Crash Cymbal | Crash Cymbal | **Timpani Hard** | **Gtr Cut Down** |
| 50 | D3 | High Tom | Standard Tom 1 | Standard Tom 1 | Room Tom 2 | Room Tom 2 | Electric Tom | **Sine-187.5Hz** | Electric Tom | Standard Tom 1 | **Brushed Tom** | **Timpani Hard** | **Gtr Slap** |
| 51 | D#3 | Ride Cymbal 1 | Ride Cymbal | Ride Cymbal | Ride Cymbal | Ride Cymbal | Ride Cymbal | **TR-808 Cymbal** | Ride Cymbal | Ride Cymbal | Ride Cymbal | **Timpani Hard** | **Gtr Click** |
| 52 | E3 | Chinese Cymbal | Chinese Cymbal | Chinese Cymbal | Chinese Cymbal | Chinese Cymbal | Reverse Cymbal | Chinese Cymbal | Reverse Cymbal | Chinese Cymbal | Chinese Cymbal | **Timpani Hard** | **Laughing** |
| 53 | F3 | Ride Bell | Ride Bell | Ride Bell | Ride Bell | Ride Bell | Ride Bell | Ride Bell | Ride Bell | Ride Bell | Ride Bell | **Timpani Hard** | **Scream** |
| 54 | F#3 | Tambourine | Tambourine | Tambourine | Tambourine | Tambourine | Tambourine | Tambourine | Tambourine | Tambourine | Tambourine | Tambourine | **Punch** |
| 55 | G3 | Splash Cymbal | Splash Cymbal | Splash Cymbal | Splash Cymbal | Splash Cymbal | Splash Cymbal | Splash Cymbal | Splash Cymbal | Splash Cymbal | Splash Cymbal | Splash Cymbal | **Heartbeat** |
| 56 | G#3 | Cowbell | Cowbell | Cowbell | Cowbell | Cowbell | Cowbell | **TR-808 Cowbell** | Cowbell | Cowbell | Cowbell | Cowbell | **Foot Step** |
| 57 | A3 | Crash Cymbal 2 | Crash Cymbal | Crash Cymbal | Crash Cymbal | Crash Cymbal | Crash Cymbal | **TR-808 Cymbal** | Crash Cymbal | Crash Cymbal | Crash Cymbal | Crash Cymbal | **Foot Step** |
| 58 | A#3 | Vibraslap | Vibra Slap | Vibra Slap | Vibra Slap | Vibra Slap | Vibra Slap | Vibra Slap | Vibra Slap | Vibra Slap | Vibra Slap | Vibra Slap | Applause |
| 59 | B3 | Ride Cymbal 2 | Ride Cymbal | Ride Cymbal | Ride Cymbal | Ride Cymbal | Ride Cymbal | Ride Cymbal | Ride Cymbal | Ride Cymbal | Ride Cymbal | **Orchestral Cymbal** | **Door Creak** |
| 60 | C4 | Hi Bongo | Bongo Rim | Bongo Rim | Bongo Rim | Bongo Rim | Bongo Rim | Bongo Rim | Bongo Rim | Bongo Rim | Bongo Rim | Bongo Rim | **Door Slam** |
| 61 | C#4 | Low Bongo | Bongo Tone | Bongo Tone | Bongo Tone | Bongo Tone | Bongo Tone | Bongo Tone | Bongo Tone | Bongo Tone | Bongo Tone | Bongo Tone | Scratch Pull |
| 62 | D4 | Mute Hi Conga | Conga High Muted | Conga High Muted | Conga High Muted | Conga High Muted | Conga High Muted | **Sine-750Hz** | Conga High Muted | Conga High Muted | Conga High Muted | Conga High Muted | **Windchimes** |
| 63 | D#4 | Open Hi Conga | Conga High Open | Conga High Open | Conga High Open | Conga High Open | Conga High Open | **Sine-750Hz** | Conga High Open | Conga High Open | Conga High Open | Conga High Open | **Car-Start** |
| 64 | E4 | Low Conga | Tumba Low | Tumba Low | Tumba Low | Tumba Low | Tumba Low | **Sine-750Hz** | Tumba Low | Tumba Low | Tumba Low | Tumba Low | **Car-Skid** |
| 65 | F4 | High Timbale | Timbale Rim | Timbale Rim | Timbale Rim | Timbale Rim | Timbale Rim | Timbale Rim | Timbale Rim | Timbale Rim | Timbale Rim | Timbale Rim | **Car-Pass** |
| 66 | F#4 | Low Timbale | Timbale Low | Timbale Low | Timbale Low | Timbale Low | Timbale Low | Timbale Low | Timbale Low | Timbale Low | Timbale Low | Timbale Low | **Car-Crash** |
| 67 | G4 | High Agogo | Agogo | Agogo | Agogo | Agogo | Agogo | Agogo | Agogo | Agogo | Agogo | Agogo | **Siren** |
| 68 | G#4 | Low Agogo | Agogo | Agogo | Agogo | Agogo | Agogo | Agogo | Agogo | Agogo | Agogo | Agogo | **Train** |
| 69 | A4 | Cabasa | Cabasa | Cabasa | Cabasa | Cabasa | Cabasa | Cabasa | Cabasa | Cabasa | Cabasa | Cabasa | **Jet** |
| 70 | A#4 | Maracas | Maracas | Maracas | Maracas | Maracas | Maracas | Maracas | Maracas | Maracas | Maracas | Maracas | **Helicopter** |
| 71 | B4 | Short Whistle | Whistle Short | Whistle Short | Whistle Short | Whistle Short | Whistle Short | Whistle Short | Whistle Short | Whistle Short | Whistle Short | Whistle Short | **Starship Noise** |
| 72 | C5 | Long Whistle | Whistle Long | Whistle Long | Whistle Long | Whistle Long | Whistle Long | Whistle Long | Whistle Long | Whistle Long | Whistle Long | Whistle Long | **Gun Shot** |
| 73 | C#5 | Short Guiro | Guiro Short | Guiro Short | Guiro Short | Guiro Short | Guiro Short | Guiro Short | Guiro Short | Guiro Short | Guiro Short | Guiro Short | **Gun Shot** |
| 74 | D5 | Long Guiro | Guiro Long | Guiro Long | Guiro Long | Guiro Long | Guiro Long | Guiro Long | Guiro Long | Guiro Long | Guiro Long | Guiro Long | **Sine-Triangle-12000H** |
| 75 | D#5 | Claves | Claves | Claves | Claves | Claves | Claves | Claves | Claves | Claves | Claves | Claves | **Explosion** |
| 76 | E5 | Hi Wood Block | Wood Block Med | Wood Block Med | Wood Block Med | Wood Block Med | Wood Block Med | Wood Block Med | Wood Block Med | Wood Block Med | Wood Block Med | Wood Block Med | **Dog** |
| 77 | F5 | Low Wood Block | Wood Block Med | Wood Block Med | Wood Block Med | Wood Block Med | Wood Block Med | Wood Block Med | Wood Block Med | Wood Block Med | Wood Block Med | Wood Block Med | **Horse Gallop** |
| 78 | F#5 | Mute Cuica | Cuica Mute | Cuica Mute | Cuica Mute | Cuica Mute | Cuica Mute | Cuica Mute | Cuica Mute | Cuica Mute | Cuica Mute | Cuica Mute | **Birds** |
| 79 | G5 | Open Cuica | Cuica Open | Cuica Open | Cuica Open | Cuica Open | Cuica Open | Cuica Open | Cuica Open | Cuica Open | Cuica Open | Cuica Open | **Rain** |
| 80 | G#5 | Mute Triangle | Triangle (Perc) | Triangle (Perc) | Triangle (Perc) | Triangle (Perc) | Triangle (Perc) | Triangle (Perc) | Triangle (Perc) | Triangle (Perc) | Triangle (Perc) | Triangle (Perc) | **Thunder** |
| 81 | A5 | Open Triangle | Triangle (Perc) | Triangle (Perc) | Triangle (Perc) | Triangle (Perc) | Triangle (Perc) | Triangle (Perc) | Triangle (Perc) | Triangle (Perc) | Triangle (Perc) | Triangle (Perc) | WhiteNoiseWave |
| 82 | A#5 | Shaker | Shaker | Shaker | Shaker | Shaker | Shaker | Shaker | Shaker | Shaker | Shaker | Shaker | **Seashore** |
| 83 | B5 | Jingle Bell | Jingle Bell | Jingle Bell | Jingle Bell | Jingle Bell | Jingle Bell | Jingle Bell | Jingle Bell | Jingle Bell | Jingle Bell | Jingle Bell | **Stream** |
| 84 | C6 | Bell Tree | Chimes | Chimes | Chimes | – | Chimes | Chimes | Chimes | Chimes | Chimes | – | **Bubbles** |
| 85 | C#6 | Castanets | Castanets | Castanets | Castanets | Castanets | Castanets | Castanets | Castanets | Castanets | Castanets | Castanets | – |
| 86 | D6 | Mute Surdo | Surdo Muted | Surdo Muted | Surdo Muted | Surdo Muted | Surdo Muted | Surdo Muted | Surdo Muted | Surdo Muted | Surdo Muted | Surdo Muted | – |
| 87 | D#6 | Open Surdo | Surdo Open | Surdo Open | Surdo Open | Surdo Open | Surdo Open | Surdo Open | Surdo Open | Surdo Open | Surdo Open | Surdo Open | – |
| 88 | E6 |  | – | – | – | – | – | – | – | – | – | Applause | – |

Notes 0–10 of the SFX kit hold GeneralUser GS's own self-test voice clips
(not drum sounds), so they are left out.
