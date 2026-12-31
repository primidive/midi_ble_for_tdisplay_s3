# Screenshots for the user guide

`make_screenshots.sh` renders the device's screens to `docs/images/*.png`
without a board: it compiles the real drawing code (`main/ui.c` and the
drawing part of `main/display.c`) for your computer, with small stand-ins
for FreeRTOS and ESP-IDF in `stub/`. The images are pixel-for-pixel what
the LCD shows, scaled 2x with a dark border.

```sh
tools/screenshots/make_screenshots.sh
```

Needs a C compiler (`cc`, e.g. Xcode command line tools) and `python3`.
Each scene (the app state to show: slot, screen, mode, selection...) is set
up in `scenes.c`, using the factory presets from `main/midi_init.h`. Add or
change scenes there, then re-run the script.
