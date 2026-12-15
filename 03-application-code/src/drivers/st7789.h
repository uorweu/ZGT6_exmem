#ifndef ST7789_H
#define ST7789_H

#include <stdint.h>

#define ST7789_WIDTH    240u
#define ST7789_HEIGHT   240u
#define ST7789_X_OFFSET 0u
#define ST7789_Y_OFFSET 0u

#define ST7789_BLACK    0x0000u
#define ST7789_WHITE    0xFFFFu
#define ST7789_YELLOW   0xFFE0u
#define ST7789_RED      0xF800u
#define ST7789_GREEN    0x04E0u
#define ST7789_BLUE     0x001Fu

void st7789_init_mode(uint8_t cpol, uint8_t cpha);
void st7789_init(void);
void st7789_set_rotation(uint8_t rot);
void st7789_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
void st7789_clear(uint16_t color);
int st7789_draw_glyph_row(uint16_t x, uint16_t y, char c, uint16_t fg, uint16_t bg, uint8_t scale, uint8_t row);
void st7789_draw_char_scaled(uint16_t x, uint16_t y, char c, uint16_t fg, uint16_t bg, uint8_t scale);
void st7789_draw_text(uint16_t x, uint16_t y, const char *text, uint16_t fg, uint16_t bg, uint8_t scale);
void st7789_draw_text_centered(uint16_t y, const char *text, uint16_t fg, uint16_t bg, uint8_t scale);

#endif
