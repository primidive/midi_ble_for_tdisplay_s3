#!/usr/bin/env python3
"""Build a songbook PDF from the song-chart Google Sheet.

Every tab whose name starts with S and a slot number (e.g. "S04 - Oasis - Wonderwall",
"S11,S12 Toto - Africa") becomes one song. Each row of a tab is one line of 4 bars
in eighth notes: a number = press that button, "-" = keep holding, text = lyric cue,
and the last column holds repeat marks such as "x2".
What each button plays is read from main/midi_init.h (notes and tempo of the slot).
If a song's title is found in a different slot in midi_init.h, that slot is used.

usage: mksongbook.py [--sheet ID | --xlsx FILE] [-o OUT.pdf] [--html-only]
The sheet has to be shared as "anyone with the link can view".
"""
import argparse, html, io, os, re, subprocess, sys, urllib.request, zipfile
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
DEFAULT_SHEET = "1qEg6BTAm46WVj3H4XPK5pPAFMaqV5v1wTTCiHXrQx4c"
NS = {"m": "http://schemas.openxmlformats.org/spreadsheetml/2006/main",
      "r": "http://schemas.openxmlformats.org/officeDocument/2006/relationships"}
STEPS = 32                      # 4 bars of eighth notes
SHARPS = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]


# ---------------------------------------------------------------- sheet reading
def col_index(ref):
    n = 0
    for ch in re.match(r"[A-Z]+", ref).group():
        n = n * 26 + ord(ch) - 64
    return n - 1


def read_xlsx(data):
    z = zipfile.ZipFile(io.BytesIO(data))
    shared = []
    if "xl/sharedStrings.xml" in z.namelist():
        for si in ET.fromstring(z.read("xl/sharedStrings.xml")).findall("m:si", NS):
            shared.append("".join(t.text or "" for t in si.iter(f"{{{NS['m']}}}t")))
    rels = {r.get("Id"): r.get("Target") for r in
            ET.fromstring(z.read("xl/_rels/workbook.xml.rels"))}
    tabs = []
    for sh in ET.fromstring(z.read("xl/workbook.xml")).find("m:sheets", NS):
        target = rels[sh.get(f"{{{NS['r']}}}id")].lstrip("/")
        path = target if target.startswith("xl/") else "xl/" + target
        rows = []
        for row in ET.fromstring(z.read(path)).iter(f"{{{NS['m']}}}row"):
            cells = {}
            for c in row.findall("m:c", NS):
                v = c.find("m:v", NS)
                if v is None or v.text is None:
                    isel = c.find("m:is", NS)
                    txt = "".join(t.text or "" for t in isel.iter(f"{{{NS['m']}}}t")) if isel is not None else ""
                elif c.get("t") == "s":
                    txt = shared[int(v.text)]
                else:
                    txt = v.text
                    if re.fullmatch(r"-?\d+\.0", txt):
                        txt = txt[:-2]
                cells[col_index(c.get("r"))] = txt.strip()
            rows.append((int(row.get("r")), cells))
        tabs.append((sh.get("name"), rows))
    return tabs


def song_from_tab(name, rows):
    m = re.match(r"((?:S\d+\s*,?\s*)+)[\s\-–]*(.*)", name)
    slots = [int(s) for s in re.findall(r"S(\d+)", m.group(1))]
    rest = m.group(2).strip()
    artist, _, title = rest.partition(" - ")
    if not title:
        artist, title = "", rest
    lines = []
    for _, cells in rows[1:]:                  # row 1 is the beat header
        steps = [cells.get(i, "") for i in range(1, STEPS + 1)]
        repeat = cells.get(STEPS + 1, "")
        if any(steps) or repeat:
            lines.append((steps, repeat))
    return {"slots": slots, "artist": artist.strip(), "title": title.strip(), "lines": lines}


# ---------------------------------------------------------------- midi_init.h
def read_slots():
    src = open(os.path.join(REPO, "main", "midi_init.h")).read()
    titles = re.findall(r'"([^"]*)"', re.search(r"songTitles\[32\]\s*=\s*\{(.*?)\};", src, re.S).group(1))
    bpm = [int(x) for x in re.findall(r"\d+", re.search(r"slotBPM\[32\]\s*=\s*\{(.*?)\};", src, re.S).group(1))]
    buttons = {}
    for n, body in re.findall(r"dataStore(\d+)\[numButtons\]\[numCols\]\s*=\s*\{(.*?)\};", src, re.S):
        rows = [[int(x) for x in r.split(",")] for r in re.findall(r"\{\s*([\d,\s]+?)\s*\}", body)]
        buttons[int(n)] = rows
    return titles, bpm, buttons


def note_name(v):
    return f"{SHARPS[v % 12]}{v // 12 - 1}"      # 60 = C4, same as the screen


def chord_name(notes):
    """Chord symbol for plain chords whose lowest note is the root; '' when unsure."""
    pcs = {n % 12 for n in notes}
    if len(pcs) < 3:
        return ""
    root = min(notes) % 12
    rel = frozenset((p - root) % 12 for p in pcs)
    shapes = {frozenset({0, 4, 7}): "", frozenset({0, 3, 7}): "m", frozenset({0, 4, 7, 10}): "7",
              frozenset({0, 4, 7, 11}): "maj7", frozenset({0, 3, 7, 10}): "m7",
              frozenset({0, 5, 7}): "sus4", frozenset({0, 2, 7}): "sus2",
              frozenset({0, 3, 6}): "dim", frozenset({0, 4, 8}): "aug"}
    return SHARPS[root] + shapes[rel] if rel in shapes else ""


# ---------------------------------------------------------------- HTML
PALETTE = ["#e8f1fb", "#e7f5ea", "#fdf1dc", "#f6e6f3"]   # buttons 1-4, 5-8, 9-12, 13-16
INK = ["#1f5fa8", "#23804a", "#a66a00", "#9a3b87"]


def btn_group(b):
    return (b - 1) // 4 if 1 <= b <= 16 else None


def render_line(steps, repeat):
    out = []
    has_text = any(s and not re.fullmatch(r"\d+|-", s) for s in steps)
    i = 0
    while i < STEPS:
        s = steps[i]
        col = i + 1
        cls = "c" + (" bar" if i % 8 == 0 else "") + (" beat" if i % 2 == 0 else "")
        if s and not re.fullmatch(r"\d+|-", s):          # lyric: runs until the next filled cell
            j = i + 1
            while j < STEPS and not steps[j]:
                j += 1
            out.append(f'<div class="lyr" style="grid-column:{col}/{j + 1}">{html.escape(s)}</div>')
            i = j
            continue
        if re.fullmatch(r"\d+", s):
            g = btn_group(int(s))
            style = f' style="background:{PALETTE[g]};color:{INK[g]};border-color:{INK[g]}"' if g is not None else ""
            held = i + 1 < STEPS and steps[i + 1] == "-"
            out.append(f'<div class="{cls}" style="grid-column:{col}">'
                       f'{"<span class=holdr></span>" if held else ""}<span class="btn"{style}>{s}</span></div>')
        elif s == "-":
            out.append(f'<div class="{cls}" style="grid-column:{col}"><span class="hold"></span></div>')
        else:
            out.append(f'<div class="{cls}" style="grid-column:{col}"></div>')
        i += 1
    out.append(f'<div class="rep" style="grid-column:{STEPS + 1}">{html.escape(repeat)}</div>')
    kind = "lyrics" if has_text else "notes"
    return f'<div class="row {kind}">{"".join(out)}</div>'


def header_row():
    cells = []
    for i in range(STEPS):
        lab = str(i // 2 % 4 + 1) if i % 2 == 0 else "+"
        cls = "h" + (" bar" if i % 8 == 0 else "") + (" off" if i % 2 else "")
        cells.append(f'<div class="{cls}">{lab}</div>')
    cells.append('<div class="h rep"></div>')
    return f'<div class="row head">{"".join(cells)}</div>'


def legend(slot, titles, buttons):
    rows = buttons.get(slot)
    if not rows:
        return ""
    grid = []
    for r in (3, 2, 1, 0):                      # 13-16 on top, 1-4 at the bottom, like the caps
        for c in range(4):
            b = r * 4 + c + 1
            notes = [n for n in rows[b - 1][:4] if n > 20]
            g = btn_group(b)
            if notes:
                ch = chord_name(notes)
                names = " ".join(note_name(n) for n in sorted(notes))
                body = (f'<div class="cn">{html.escape(ch)}</div>' if ch else "") + f'<div class="nn">{names}</div>'
            else:
                body = '<div class="nn empty">—</div>'
            grid.append(f'<div class="key" style="border-color:{INK[g]}">'
                        f'<span class="kn" style="background:{PALETTE[g]};color:{INK[g]}">{b}</span>{body}</div>')
    return (f'<div class="legend"><div class="lt">Slot {slot} · {html.escape(titles[slot - 1])}</div>'
            f'<div class="keys">{"".join(grid)}</div></div>')


CSS = """
@page { size: letter; margin: 0.5in 0.5in 0.55in; }
* { box-sizing: border-box; }
html, body { -webkit-print-color-adjust: exact; print-color-adjust: exact; }
body { font: 10pt -apple-system, "Helvetica Neue", Helvetica, Arial, sans-serif; color: #1d1d1f; margin: 0; }
.cover { height: 8.8in; display: flex; flex-direction: column; justify-content: center; }
.cover h1 { font-size: 40pt; margin: 0 0 4pt; letter-spacing: -0.5pt; }
.cover .sub { font-size: 13pt; color: #555; margin-bottom: 36pt; }
.toc { border-collapse: collapse; font-size: 12pt; width: 100%; max-width: 5.5in; }
.toc td { padding: 7pt 6pt; border-bottom: 0.5pt solid #ddd; }
.toc td.s { color: #777; width: 1.1in; } .toc td.b { color: #777; text-align: right; }
.howto { margin-top: 40pt; font-size: 10pt; color: #333; max-width: 6.5in; line-height: 1.5; }
.howto h3 { font-size: 11pt; margin: 0 0 6pt; }
.howto .ex { display: inline-flex; align-items: center; vertical-align: middle; width: 60pt; height: 16pt; position: relative; }
.song { page-break-before: always; }
.st { display: flex; align-items: baseline; justify-content: space-between; border-bottom: 1.5pt solid #1d1d1f; padding-bottom: 4pt; margin-bottom: 8pt; }
.st h2 { margin: 0; font-size: 20pt; } .st .ar { color: #555; font-size: 12pt; margin-left: 8pt; font-weight: 400; }
.st .meta { font-size: 10pt; color: #444; text-align: right; }
.wr { font-size: 8.5pt; color: #555; margin: -4pt 0 8pt; }
.chart { margin-bottom: 12pt; }
.row { display: grid; grid-template-columns: repeat(32, 1fr) 22pt; align-items: center; break-inside: avoid; }
.row.notes { height: 19pt; }
.row.lyrics { height: 14pt; margin-top: 3pt; }
.row.head { height: 13pt; border-bottom: 0.75pt solid #999; margin-bottom: 2pt; }
.h { text-align: center; font-size: 7.5pt; font-weight: 600; color: #333; height: 100%; line-height: 13pt; }
.h.off { color: #aaa; font-weight: 400; }
.c { height: 100%; position: relative; display: flex; align-items: center; justify-content: center; }
.row.notes .c.beat { background: #f8f9fa; }
.row.notes .c.bar { border-left: 0.75pt solid #999; }
.row.notes .c:nth-child(32) { border-right: 0.75pt solid #999; }
.h.bar { border-left: 0.75pt solid #999; }
.btn { position: relative; z-index: 2; min-width: 15pt; height: 15pt; padding: 0 2pt; border-radius: 4pt; border: 0.9pt solid #888;
       display: inline-flex; align-items: center; justify-content: center; font-weight: 700; font-size: 8.5pt; background: #fff; }
.hold { position: absolute; left: 0; right: 0; top: 50%; height: 2.2pt; margin-top: -1.1pt; background: #9aa3ad; z-index: 1; }
.holdr { position: absolute; left: 50%; right: 0; top: 50%; height: 2.2pt; margin-top: -1.1pt; background: #9aa3ad; z-index: 1; }
.lyr { font-style: italic; font-size: 8.5pt; color: #444; white-space: nowrap; overflow: visible; padding-left: 2pt; }
.rep { text-align: center; font-weight: 700; font-size: 9pt; color: #c0392b; }
.legends { display: flex; gap: 18pt; break-inside: avoid; margin-top: 6pt; }
.legend { flex: 1; max-width: 3.6in; }
.lt { font-size: 9pt; font-weight: 700; margin-bottom: 4pt; color: #333; }
.keys { display: grid; grid-template-columns: repeat(4, 1fr); gap: 3pt; }
.key { border: 0.75pt solid #999; border-radius: 4pt; padding: 3pt 4pt 4pt; min-height: 36pt; position: relative; }
.kn { display: inline-block; font-weight: 700; font-size: 8pt; border-radius: 3pt; padding: 0 3pt; }
.cn { font-weight: 700; font-size: 9pt; margin-top: 2pt; }
.nn { font-size: 7pt; color: #555; margin-top: 1pt; } .nn.empty { color: #bbb; }
.foot { margin-top: 10pt; font-size: 7.5pt; color: #888; }
"""


# songwriters, shown on each song page (keyed by song title, lower case)
WRITERS = {
    "wonderwall": "Noel Gallagher",
    "africa": "David Paich and Jeff Porcaro",
    "jump": "Eddie Van Halen, Alex Van Halen, Michael Anthony and David Lee Roth",
}


def writer_line(song):
    w = WRITERS.get(song["title"].strip().lower())
    if not w:
        return ""
    by = f" · performed by {html.escape(song['artist'])}" if song["artist"] else ""
    return f'<div class="wr">Written by {html.escape(w)}{by}</div>'


def slot_label(slots):
    return ("Slots " if len(slots) > 1 else "Slot ") + ", ".join(map(str, slots))


def build_html(songs, titles, bpm, buttons, sheet_id):
    toc = "".join(
        f'<tr><td class="s">{slot_label(song["slots"])}</td>'
        f'<td><b>{html.escape(song["title"])}</b> &nbsp;<span style="color:#666">{html.escape(song["artist"])}</span></td>'
        f'<td class="b">{bpm[song["slots"][0] - 1]} BPM</td></tr>' for song in songs)
    ex_btn = f'<span class="btn" style="background:{PALETTE[0]};color:{INK[0]};border-color:{INK[0]}">3</span>'
    cover = f"""
<section class="cover">
  <h1>Songbook</h1>
  <div class="sub">Button charts for the BLE/USB MIDI chord controller</div>
  <table class="toc">{toc}</table>
  <div class="howto">
    <h3>How to read the charts</h3>
    Each line is 4 bars, counted in eighth notes (1 + 2 + 3 + 4 +). Select the song's slot with
    <b>&lt;</b> / <b>&gt;</b> before you start.<br>
    <span class="ex">{ex_btn}<span class="holdr" style="left:12pt;right:0"></span></span>
    press the button on that count and keep holding it for as long as the grey line runs;
    let go where the line ends.<br>
    <i>Italic text</i> is a lyric cue: it starts on the count where it is sung.
    <b style="color:#c0392b">x2</b> at the end of a line means play that line twice.<br>
    Button colours match the rows of the caps: <span style="color:{INK[0]}"><b>1–4</b></span> bottom row,
    <span style="color:{INK[1]}"><b>5–8</b></span>, <span style="color:{INK[2]}"><b>9–12</b></span>,
    <span style="color:{INK[3]}"><b>13–16</b></span> top row. The key at the bottom of each song shows
    what every button plays in that slot.
  </div>
  <div class="foot">The songs belong to their writers, who are named on each song's page. The
    lyric cues are there to help you find your place while playing.</div>
</section>"""
    body = []
    for song in songs:
        slots = song["slots"]
        meta = slot_label(slots) + f"<br>{bpm[slots[0] - 1]} BPM"
        lines = "".join(render_line(st, rp) for st, rp in song["lines"])
        legends = "".join(legend(s, titles, buttons) for s in slots)
        body.append(f"""
<section class="song">
  <div class="st"><h2>{html.escape(song["title"])}<span class="ar">{html.escape(song["artist"])}</span></h2>
    <div class="meta">{meta}</div></div>
  {writer_line(song)}
  <div class="chart">{header_row()}{lines}</div>
  <div class="legends">{legends}</div>
</section>""")
    return f'<!DOCTYPE html><html><head><meta charset="utf-8"><title>Songbook</title><style>{CSS}</style></head><body>{cover}{"".join(body)}</body></html>'


# ---------------------------------------------------------------- main
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--sheet", default=DEFAULT_SHEET)
    ap.add_argument("--xlsx")
    ap.add_argument("-o", "--out", default=os.path.join(REPO, "docs", "SONGBOOK.pdf"))
    ap.add_argument("--html-only", action="store_true")
    a = ap.parse_args()
    if a.xlsx:
        data = open(a.xlsx, "rb").read()
    else:
        url = f"https://docs.google.com/spreadsheets/d/{a.sheet}/export?format=xlsx"
        with urllib.request.urlopen(url) as r:
            data = r.read()
        if not data.startswith(b"PK"):
            sys.exit("could not download the sheet: is it shared as 'anyone with the link'?")
    tabs = read_xlsx(data)
    songs = [song_from_tab(n, rows) for n, rows in tabs if re.match(r"S\d", n)]
    if not songs:
        sys.exit("no tabs named S<slot>...")
    titles, bpm, buttons = read_slots()
    for song in songs:                          # slots move: find the song by its title
        exact = [i + 1 for i, t in enumerate(titles) if t.strip().lower() == song["title"].lower()]
        if exact and not any(titles[x - 1].strip().lower() == song["title"].lower() for x in song["slots"]):
            print(f'{song["title"]}: tab says slot {",".join(map(str, song["slots"]))}, '
                  f'midi_init.h has it in slot {",".join(map(str, exact))}')
            song["slots"] = exact
    out_html = os.path.splitext(a.out)[0] + ".html"
    open(out_html, "w").write(build_html(songs, titles, bpm, buttons, a.sheet))
    print(f"{len(songs)} songs: " + ", ".join(s["title"] for s in songs))
    if a.html_only:
        print("written", out_html)
        return
    render = os.path.join(HERE, "render")
    if not os.path.exists(render) or os.path.getmtime(render) < os.path.getmtime(render + ".swift"):
        subprocess.run(["swiftc", "-O", "-o", render, render + ".swift"], check=True)
    subprocess.run([render, out_html, a.out, "612", "792", "0", "0", "0"], check=True)
    os.remove(out_html)


if __name__ == "__main__":
    main()
