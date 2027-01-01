#!/usr/bin/env python3
"""Write one slot file per song into docs/slot_data/, named by song title.

The files use the same text format as the board's slot files (the web editor
at http://<board>.local/presets), without a slot number, so any song can be
pasted into any slot. The data comes from main/midi_init.h (the factory
slots, kept in step with DEV1's slot files).

usage: tools/mkslotdata.py [--slots 3,4,...] [--out DIR]
Existing files are overwritten only for the songs written; nothing is ever
deleted or renamed. A song renamed on DEV1 gets a new file and its old file
stays, so the folder keeps growing as a library (songs added by hand are
left alone too).
"""
import argparse, os, re

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NUM_STEPS = 32

HEADER = """\
# MIDI controller preset - paste into any slot in the web editor (rows = buttons 1-16)
# N1-N4 = notes 21-108 (20 = no note), PAT = patch 1-128 (129-271 = extra patch
# table in midi_init.h, 0 = none), CH = MIDI channel 1-16, VEL = note velocity 0-127 (0 = silent)
# TITLE = song name shown at the top of the screen (up to 31 characters)
# SEQ = sequencer steps 1-32: + = every time, - = never, or a hex digit 0-F
# for which of 4 repeats it plays in (8 = 1st, 4 = 2nd, 2 = 3rd, 1 = 4th;
# e.g. A = 1st and 3rd), M = A (plays by itself), H (plays only while the
# button is held), T (a press turns it on / off) or O (off: the button just
# plays its chord), G% = how much of each step
# the notes sound, 5-95 in steps of 5, DR = what the steps play: B (the button's notes)
# or a drum note 21-88 sent on channel 10, KIT = drum kit for DR notes: 1, 2,
# 9, 17, 25, 26, 27, 33, 41, 49 or 57 (no effect when DR is B), SVEL = velocity of the
# sequencer's notes 0-127 (0 = silent)
# BPM = sequencer tempo for this song (30-300)
"""


def read_init(path):
    src = open(path).read()
    titles = re.findall(r'"([^"]*)"', re.search(r"songTitles\[32\]\s*=\s*\{(.*?)\};", src, re.S).group(1))
    bpm = [int(x) for x in re.findall(r"\d+", re.search(r"slotBPM\[32\]\s*=\s*\{(.*?)\};", src, re.S).group(1))]
    data = {}
    for n, body in re.findall(r"dataStore(\d+)\[numButtons\]\[numCols\]\s*=\s*\{(.*?)\};", src, re.S):
        data[int(n)] = [[int(x) for x in r.split(",")] for r in re.findall(r"\{\s*([\d,\s]+?)\s*\}", body)]
    seq = {}
    for n, body in re.findall(r"seqStore(\d+)\[numButtons\]\s*=\s*\{(.*?)\};", src, re.S):
        rows = re.findall(r'\{\s*"([^"]{32})",\s*\'(.)\',\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+)\s*\}', body)
        seq[int(n)] = [(st, m, int(g), int(d), int(k), int(v)) for st, m, g, d, k, v in rows]
    return titles, bpm, data, seq


def file_name(title):
    name = re.sub(r"[/\\:]+", "-", title.strip())
    name = re.sub(r"[^\w.\- ]", "", name).strip().replace(" ", "_")
    return (name or "untitled") + ".txt"


def format_slot(title, bpm, rows, seqrows):
    out = [HEADER, f"TITLE: {title}\n", f"BPM: {bpm}\n",
           f"#      N1   N2   N3   N4  PAT   CH  VEL  {'SEQ':<{NUM_STEPS}}  M   G%  DR  KIT  SVEL\n"]
    for b in range(16):
        n = rows[b]
        st, m, g, d, k, v = seqrows[b] if seqrows else ("-" * NUM_STEPS, "A", 25, 0, 1, 100)
        drum = str(d) if d else "B"
        out.append(f"B{b + 1:<3d} {n[0]:4d} {n[1]:4d} {n[2]:4d} {n[3]:4d} {n[4]:4d} {n[5]:4d} {n[6]:4d}"
                   f"  {st}  {m}  {g:3d}  {drum:>2s}  {k:3d}  {v:4d}\n")
    return "".join(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--slots", help="comma-separated slot numbers (default: all 32)")
    ap.add_argument("--out", default=os.path.join(REPO, "docs", "slot_data"))
    a = ap.parse_args()
    titles, bpm, data, seq = read_init(os.path.join(REPO, "main", "midi_init.h"))
    slots = [int(x) for x in a.slots.split(",")] if a.slots else range(1, 33)
    os.makedirs(a.out, exist_ok=True)
    for s in slots:
        name = file_name(titles[s - 1])
        with open(os.path.join(a.out, name), "w") as f:
            f.write(format_slot(titles[s - 1], bpm[s - 1], data[s], seq.get(s)))
        print(f"slot {s:2d} -> {name}")


if __name__ == "__main__":
    main()
