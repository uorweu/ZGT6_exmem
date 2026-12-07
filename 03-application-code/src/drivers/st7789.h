#ifndef ST7789_H
#define ST7789_H

#include <stdint.h>

/*
 * ST7789 SPI TFT LCD driver ("54tft -spi st7789") over shared SPI2.
 * Control GPIOs on DevEBox header J2:
 *   PA1 (J2.26) -> TFT_CS  (active LOW, 10k pull-up to 3V3)
 *   PA2 (J2.25) -> TFT_DC  (LOW = command, HIGH = data)
 *   PA3 (J2.28) -> TFT_RST (active LOW)
 *   PA4 (J2.27) -> TFT_BL  (HIGH = backlight ON)
 */

#define ST7789_WIDTH    240u
#define ST7789_HEIGHT   240u
#define ST7789_X_OFFSET 0u
#define ST7789_Y_OFFSET 0u

/* RGB565 colors (5-bit R, 6-bit G, 5-bit B). */
#define ST7789_BLACK    0x0000u
#define ST7789_WHITE    0xFFFFu
#define ST7789_YELLOW   0xFFE0u
#define ST7789_RED      0xF800u
#define ST7789_GREEN    0x07E0u
#define ST7789_BLUE     0x001Fu

void st7789_init(void);
void st7789_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
void st7789_clear(uint16_t color);
void st7789_draw_char_scaled(uint16_t x, uint16_t y, char c, uint16_t fg, uint16_t bg, uint8_t scale);
void st7789_draw_text_centered(const char *text, uint16_t fg, uint16_t bg, uint8_t scale);

#endif
