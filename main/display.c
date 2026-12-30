#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_lcd_io_i80.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_st7789.h"
#include "display.h"
#include "font8x8.h"

static const char *TAG = "display";

/* ---- T-Display-S3 pin map ---- */
#define PIN_LCD_POWER   GPIO_NUM_15   /* LCD power enable (needed on battery) */
#define PIN_LCD_BL      GPIO_NUM_38   /* backlight */
#define PIN_LCD_RD      GPIO_NUM_9    /* read strobe - must be held high */
#define PIN_LCD_WR      GPIO_NUM_8
#define PIN_LCD_DC      GPIO_NUM_7
#define PIN_LCD_CS      GPIO_NUM_6
#define PIN_LCD_RST     GPIO_NUM_5
#define PIN_LCD_D0      GPIO_NUM_39
#define PIN_LCD_D1      GPIO_NUM_40
#define PIN_LCD_D2      GPIO_NUM_41
#define PIN_LCD_D3      GPIO_NUM_42
#define PIN_LCD_D4      GPIO_NUM_45
#define PIN_LCD_D5      GPIO_NUM_46
#define PIN_LCD_D6      GPIO_NUM_47
#define PIN_LCD_D7      GPIO_NUM_48

#define LCD_PCLK_HZ     (10 * 1000 * 1000)
#define FB_BYTES        (DISPLAY_W * DISPLAY_H * sizeof(uint16_t))

static esp_lcd_panel_handle_t s_panel;
static uint16_t *s_fb;
static SemaphoreHandle_t s_flush_done;

static bool IRAM_ATTR on_flush_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *edata, void *ctx)
{
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(s_flush_done, &woken);
    return woken == pdTRUE;
}

void display_init(void)
{
    gpio_config_t out_cfg = {
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = (1ULL << PIN_LCD_POWER) | (1ULL << PIN_LCD_RD) | (1ULL << PIN_LCD_BL),
    };
    ESP_ERROR_CHECK(gpio_config(&out_cfg));
    gpio_set_level(PIN_LCD_POWER, 1);
    gpio_set_level(PIN_LCD_RD, 1);
    gpio_set_level(PIN_LCD_BL, 0);

    s_flush_done = xSemaphoreCreateBinary();
    s_fb = heap_caps_malloc(FB_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    assert(s_flush_done && s_fb);

    esp_lcd_i80_bus_handle_t bus = NULL;
    esp_lcd_i80_bus_config_t bus_cfg = {
        .clk_src = LCD_CLK_SRC_DEFAULT,
        .dc_gpio_num = PIN_LCD_DC,
        .wr_gpio_num = PIN_LCD_WR,
        .data_gpio_nums = {
            PIN_LCD_D0, PIN_LCD_D1, PIN_LCD_D2, PIN_LCD_D3,
            PIN_LCD_D4, PIN_LCD_D5, PIN_LCD_D6, PIN_LCD_D7,
        },
        .bus_width = 8,
        .max_transfer_bytes = FB_BYTES,
        .dma_burst_size = 64,
    };
    ESP_ERROR_CHECK(esp_lcd_new_i80_bus(&bus_cfg, &bus));

    esp_lcd_panel_io_handle_t io = NULL;
    esp_lcd_panel_io_i80_config_t io_cfg = {
        .cs_gpio_num = PIN_LCD_CS,
        .pclk_hz = LCD_PCLK_HZ,
        .trans_queue_depth = 10,
        .on_color_trans_done = on_flush_done,
        .dc_levels = {
            .dc_idle_level = 0,
            .dc_cmd_level = 0,
            .dc_dummy_level = 0,
            .dc_data_level = 1,
        },
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_i80(bus, &io_cfg, &io));

    esp_lcd_panel_dev_config_t panel_cfg = {
        .reset_gpio_num = PIN_LCD_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(io, &panel_cfg, &s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(s_panel));
    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(s_panel, true));
    /* Landscape: swap axes, mirror Y; the 170-px visible area starts 35 px into
     * the controller's 240-px RAM */
    ESP_ERROR_CHECK(esp_lcd_panel_swap_xy(s_panel, true));
    ESP_ERROR_CHECK(esp_lcd_panel_mirror(s_panel, false, true));
    ESP_ERROR_CHECK(esp_lcd_panel_set_gap(s_panel, 0, 35));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(s_panel, true));
    ESP_LOGI(TAG, "Display ready");
}

void display_backlight(int on)
{
    gpio_set_level(PIN_LCD_BL, on ? 1 : 0);
}

void display_fill(uint16_t color)
{
    for (int i = 0; i < DISPLAY_W * DISPLAY_H; i++) {
        s_fb[i] = color;
    }
}

void display_fill_rect(int x, int y, int w, int h, uint16_t color)
{
    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = (x + w) > DISPLAY_W ? DISPLAY_W : (x + w);
    int y1 = (y + h) > DISPLAY_H ? DISPLAY_H : (y + h);
    for (int py = y0; py < y1; py++) {
        for (int px = x0; px < x1; px++) {
            s_fb[py * DISPLAY_W + px] = color;
        }
    }
}

/* Extra glyphs on control codes (see DISPLAY_ARROW_* in display.h);
 * bit 0 = leftmost column, like font8x8 */
static const uint8_t s_arrows[4][8] = {
    {0x08, 0x1C, 0x3E, 0x08, 0x08, 0x08, 0x08, 0x00},   /* \x01 up */
    {0x08, 0x08, 0x08, 0x08, 0x3E, 0x1C, 0x08, 0x00},   /* \x02 down */
    {0x00, 0x04, 0x06, 0x7F, 0x06, 0x04, 0x00, 0x00},   /* \x03 left */
    {0x00, 0x10, 0x30, 0x7F, 0x30, 0x10, 0x00, 0x00},   /* \x04 right */
};

static const uint8_t *glyph(char c)
{
    if (c >= 1 && c <= 4) {
        return s_arrows[c - 1];
    }
    if (c < FONT8X8_FIRST || c > FONT8X8_LAST) {
        c = '?';
    }
    return font8x8[c - FONT8X8_FIRST];
}

static void draw_char(int x, int y, char c, int scale, uint16_t color)
{
    const uint8_t *rows = glyph(c);
    for (int row = 0; row < 8; row++) {
        for (int col = 0; col < 8; col++) {
            if (rows[row] & (1 << col)) {
                display_fill_rect(x + col * scale, y + row * scale, scale, scale, color);
            }
        }
    }
}

void display_text(int x, int y, const char *s, int scale, uint16_t color)
{
    for (; *s; s++, x += 8 * scale) {
        draw_char(x, y, *s, scale, color);
    }
}

void display_text_ex(int x, int y, const char *s, int wnum, int wden, int hscale, uint16_t color)
{
    const int cw = 8 * wnum / wden;                     /* output character width */
    for (; *s; s++, x += cw) {
        const uint8_t *rows = glyph(*s);
        for (int row = 0; row < 8; row++) {
            for (int ox = 0; ox < cw; ox++) {
                if (rows[row] & (1 << (ox * wden / wnum))) {   /* nearest source column */
                    display_fill_rect(x + ox, y + row * hscale, 1, hscale, color);
                }
            }
        }
    }
}

void display_text_centered(int y, const char *s, int scale, uint16_t color)
{
    int x = (DISPLAY_W - (int)strlen(s) * 8 * scale) / 2;
    display_text(x, y, s, scale, color);
}

void display_flush(void)
{
    ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(s_panel, 0, 0, DISPLAY_W, DISPLAY_H, s_fb));
    /* Wait for the DMA transfer to finish before the framebuffer is touched again */
    xSemaphoreTake(s_flush_done, portMAX_DELAY);
}
