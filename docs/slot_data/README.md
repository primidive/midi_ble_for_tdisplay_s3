# Slot data: songs to copy into your slots

Each `.txt` file here is one song, set up for the controller's 16 buttons:
notes, sounds (patches), channels, velocities, sequencer steps and tempo. The
files aren't tied to a slot number, so you can put any song into any of the 32
slots.

## Putting a song into a slot

1. Open the song's `.txt` file here and copy all of it.
2. On a computer or phone on the same Wi-Fi as the controller, open the web
   editor: `http://tdisplay-s3.local/presets` (the address is also on the
   controller's INFO screen, on the **Editor** line).
3. Choose the slot you want to replace, select everything in the text box,
   paste the song over it and press **Save**.

The controller uses the new song straight away. The slot's old contents are
replaced, so copy them somewhere first if you want to keep them.

From a terminal, the same thing is one command (here the song "Jump" into slot
29):

```sh
curl -X PUT --data-binary @Jump.txt http://tdisplay-s3.local/presets/slot29.txt
```

## The format

Lines starting with `#` are comments. `TITLE` is the name shown at the top of
the screen (up to 31 characters), and `BPM` is the sequencer tempo. Then come
16 rows, one per button (`B1` to `B16`):

| Column | Meaning |
|---|---|
| N1–N4 | The notes of the chord, 21–108 (60 = middle C); 20 = no note |
| PAT | Patch (sound) 1–128, or 129–271 for the extra patches |
| CH | MIDI channel 1–16 (10 = drums) |
| VEL | How hard the notes are played, 0–127 |
| SEQ | The 32 sequencer steps: `-` never, `+` every time, or `0`–`F` for which of the 4 repeats |
| M | `A` plays by itself, `H` while held, `T` a press turns it on / off, `O` off |
| G% | How long each step's notes sound, 5–95 |
| DR | `B` = the steps play the button's notes, or a drum note 21–88 |
| KIT | Drum kit for DR notes |
| SVEL | Velocity of the sequencer's notes, 0–127 |

The [user guide](../USER_GUIDE.md) explains every column, and has the list of
patch numbers and drum sounds.

## Adding a song

Set the song up in a slot on the controller, then copy the text from the web
editor into a new file here named after the song, e.g. `My_Song.txt` (use `_`
instead of spaces, and leave out the `# Slot N` number from the first line).

Files are never removed from this folder: when a song is renamed, the new
name gets its own file and the old one stays.

## About the songs

The song titles refer to songs that belong to their writers and publishers.
These files hold only button set-ups (notes, sounds and rhythm steps) for
playing along, not recordings, sheet music or lyrics.
