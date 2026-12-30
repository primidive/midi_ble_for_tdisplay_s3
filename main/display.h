/*
 * Minimal framebuffer driver for the LilyGO T-Display-S3 (ST7789, 8-bit i80 bus).
 * Drawing functions write to an in-RAM framebuffer; call display_flush() to
 * push it to the screen. Not thread-safe - callers must serialise access.
 */
#pragma once
#include <stdint.h>

#define DISPLAY_W 320
#define DISPLAY_H 170

/* RGB565, byte-swapped because the 8-bit bus sends the high byte first */
#define DISPLAY_RGB565(r, g, b) ((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))
#define DISPLAY_RGB(r, g, b) \
    ((uint16_t)((DISPLAY_RGB565(r, g, b) >> 8) | ((DISPLAY_RGB565(r, g, b) & 0xFF) << 8)))

void display_init(void);
void display_fill(uint16_t color);
void display_fill_rect(int x, int y, int w, int h, uint16_t color);
/* Arrow characters for display_text / display_text_ex strings */
#define DISPLAY_ARROW_UP    "\x01"
#define DISPLAY_ARROW_DOWN  "\x02"
#define DISPLAY_ARROW_LEFT  "\x03"
#define DISPLAY_ARROW_RIGHT "\x04"

void display_text(int x, int y, const char *s, int scale, uint16_t color);
/* Text with separate horizontal (wnum/wden) and vertical (hscale) scaling,
 * e.g. 3/2 x 2 gives 12x16-pixel characters. */
void display_text_ex(int x, int y, const char *s, int wnum, int wden, int hscale, uint16_t color);
void display_text_centered(int y, const char *s, int scale, uint16_t color);
void display_flush(void);
void display_backlight(int on);
