#include "st7789.h"
#include "spi.h"

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

#define RCC_AHB1ENR  REG32(0x40023830u)
#define GPIOA_BASE   0x40020000u
#define GPIOA_MODER  REG32(GPIOA_BASE + 0x00u)
#define GPIOA_OTYPER REG32(GPIOA_BASE + 0x04u)
#define GPIOA_OSPEED REG32(GPIOA_BASE + 0x08u)
#define GPIOA_PUPDR  REG32(GPIOA_BASE + 0x0Cu)
#define GPIOA_BSRR   REG32(GPIOA_BASE + 0x18u)

#define SYSTICK_CTRL REG32(0xE000E010u)
#define SYSTICK_LOAD REG32(0xE000E014u)
#define SYSTICK_VAL  REG32(0xE000E018u)

#define PIN_CS  (1u << 1) /* PA1, J2.26 */
#define PIN_DC  (1u << 2) /* PA2, J2.25 */
#define PIN_RST (1u << 3) /* PA3, J2.28 */
#define PIN_BL  (1u << 4) /* PA4, J2.27 */

/*
 * SPI2 configuration for ST7789 at PCLK1 = 16 MHz:
 *   br_div = 2 -> 16 MHz / 8 = 2 MHz (safe on breadboard jumper wires).
 *   8-pin CS-equipped ST7789 boards use Mode 0 (CPOL=0, CPHA=0).
 *   If your module requires Mode 3, change cpol/cpha to 1u/1u.
 */
static const spi_config_t st7789_spi_cfg = {
    .cpol   = 0u,
    .cpha   = 0u,
    .br_div = 2u,
};

static void delay_ms(uint32_t ms)
{
    /* 1 ms at 16 MHz HCLK, polled without SysTick interrupts. */
    SYSTICK_CTRL = 0u;
    SYSTICK_LOAD = 16000u - 1u;
    SYSTICK_VAL  = 0u;
    SYSTICK_CTRL = (1u << 2) | 1u;

    for (uint32_t i = 0u; i < ms; ++i) {
        (void)SYSTICK_CTRL;
        while ((SYSTICK_CTRL & (1u << 16)) == 0u) {
        }
    }
}

static void cs_low(void)  { GPIOA_BSRR = PIN_CS << 16; }
static void cs_high(void) { GPIOA_BSRR = PIN_CS; }
static void dc_cmd(void)  { GPIOA_BSRR = PIN_DC << 16; }
static void dc_data(void) { GPIOA_BSRR = PIN_DC; }

static void st7789_write_cmd(uint8_t cmd)
{
    (void)spi2_configure(&st7789_spi_cfg);
    dc_cmd();
    cs_low();
    (void)spi2_transfer_byte(cmd, (uint8_t *)0);
    (void)spi2_wait_idle();
    cs_high();
}

static void st7789_write_cmd_data(uint8_t cmd, const uint8_t *data, uint32_t len)
{
    (void)spi2_configure(&st7789_spi_cfg);
    dc_cmd();
    cs_low();
    (void)spi2_transfer_byte(cmd, (uint8_t *)0);
    (void)spi2_wait_idle();

    if (len > 0u) {
        dc_data();
        for (uint32_t i = 0u; i < len; ++i) {
            (void)spi2_transfer_byte(data[i], (uint8_t *)0);
        }
        (void)spi2_wait_idle();
    }
    cs_high();
}

static void st7789_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    uint16_t cx0 = (uint16_t)(x0 + ST7789_X_OFFSET);
    uint16_t cx1 = (uint16_t)(x1 + ST7789_X_OFFSET);
    uint16_t cy0 = (uint16_t)(y0 + ST7789_Y_OFFSET);
    uint16_t cy1 = (uint16_t)(y1 + ST7789_Y_OFFSET);

    uint8_t col_args[4];
    col_args[0] = (uint8_t)(cx0 >> 8);
    col_args[1] = (uint8_t)(cx0 & 0xFFu);
    col_args[2] = (uint8_t)(cx1 >> 8);
    col_args[3] = (uint8_t)(cx1 & 0xFFu);
    st7789_write_cmd_data(0x2Au, col_args, 4u); /* CASET */

    uint8_t row_args[4];
    row_args[0] = (uint8_t)(cy0 >> 8);
    row_args[1] = (uint8_t)(cy0 & 0xFFu);
    row_args[2] = (uint8_t)(cy1 >> 8);
    row_args[3] = (uint8_t)(cy1 & 0xFFu);
    st7789_write_cmd_data(0x2Bu, row_args, 4u); /* RASET */
}

void st7789_init(void)
{
    /* Enable GPIOA clock (bit 0) without disturbing FSMC ports. */
    RCC_AHB1ENR |= (1u << 0);
    (void)RCC_AHB1ENR;

    /* Preload CS=HIGH, DC=HIGH, RST=HIGH, BL=LOW before enabling outputs. */
    GPIOA_BSRR = PIN_CS | PIN_DC | PIN_RST | (PIN_BL << 16);

    /* Configure PA1..PA4 as push-pull outputs, high speed, no pull. */
    uint32_t pins_mask = PIN_CS | PIN_DC | PIN_RST | PIN_BL;
    uint32_t field_mask = (3u << 2) | (3u << 4) | (3u << 6) | (3u << 8);
    GPIOA_OTYPER &= ~pins_mask;
    GPIOA_OSPEED  = (GPIOA_OSPEED & ~field_mask)
                  | (2u << 2) | (2u << 4) | (2u << 6) | (2u << 8);
    GPIOA_PUPDR  &= ~field_mask;
    GPIOA_MODER   = (GPIOA_MODER  & ~field_mask)
                  | (1u << 2) | (1u << 4) | (1u << 6) | (1u << 8);

    /* Hardware reset pulse. */
    GPIOA_BSRR = PIN_RST << 16;
    delay_ms(20u);
    GPIOA_BSRR = PIN_RST;
    delay_ms(120u);

    /* Standard ST7789 initialization sequence (16-bit RGB565, IPS INVON). */
    st7789_write_cmd(0x01u); /* SWRESET */
    delay_ms(150u);

    st7789_write_cmd(0x11u); /* SLPOUT */
    delay_ms(120u);

    uint8_t colmod = 0x55u;  /* 16-bit/pixel RGB565 */
    st7789_write_cmd_data(0x3Au, &colmod, 1u); /* COLMOD */
    delay_ms(10u);

    uint8_t madctl = 0x00u;  /* Top-to-bottom, left-to-right, RGB order */
    st7789_write_cmd_data(0x36u, &madctl, 1u); /* MADCTL */

    st7789_write_cmd(0x21u); /* INVON (required for true colors on IPS ST7789) */
    delay_ms(10u);

    st7789_write_cmd(0x13u); /* NORON */
    delay_ms(10u);

    st7789_write_cmd(0x29u); /* DISPON */
    delay_ms(20u);

    /* Turn backlight ON (PA4 HIGH). */
    GPIOA_BSRR = PIN_BL;
}

void st7789_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
    if (w == 0u || h == 0u) {
        return;
    }

    st7789_set_window(x, y, (uint16_t)(x + w - 1u), (uint16_t)(y + h - 1u));

    uint8_t hi = (uint8_t)(color >> 8);
    uint8_t lo = (uint8_t)(color & 0xFFu);
    uint32_t total = (uint32_t)w * (uint32_t)h;

    (void)spi2_configure(&st7789_spi_cfg);
    dc_cmd();
    cs_low();
    (void)spi2_transfer_byte(0x2Cu, (uint8_t *)0); /* RAMWR */
    (void)spi2_wait_idle();

    dc_data();
    for (uint32_t i = 0u; i < total; ++i) {
        (void)spi2_transfer_byte(hi, (uint8_t *)0);
        (void)spi2_transfer_byte(lo, (uint8_t *)0);
    }
    (void)spi2_wait_idle();
    cs_high();
}

void st7789_clear(uint16_t color)
{
    /* Clear full 240x320 ST7789 GRAM so no uninitialized edge strip remains. */
    st7789_fill_rect(0u, 0u, 240u, 320u, color);
}

/* Compact 5x7 bitmap glyphs stored in external NOR .rodata (bit 4 = left). */
static const uint8_t glyph_H[7] = {
    0x11u, 0x11u, 0x11u, 0x1Fu, 0x11u, 0x11u, 0x11u
};
static const uint8_t glyph_I[7] = {
    0x1Fu, 0x04u, 0x04u, 0x04u, 0x04u, 0x04u, 0x1Fu
};
static const uint8_t glyph_BANG[7] = {
    0x04u, 0x04u, 0x04u, 0x04u, 0x04u, 0x00u, 0x04u
};
static const uint8_t glyph_SPACE[7] = {
    0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u
};

static const uint8_t *lookup_glyph(char c)
{
    if (c == 'H' || c == 'h') {
        return glyph_H;
    }
    if (c == 'I' || c == 'i') {
        return glyph_I;
    }
    if (c == '!') {
        return glyph_BANG;
    }
    return glyph_SPACE;
}

void st7789_draw_char_scaled(uint16_t x, uint16_t y, char c, uint16_t fg, uint16_t bg, uint8_t scale)
{
    if (scale == 0u) {
        return;
    }
    const uint8_t *rows = lookup_glyph(c);
    uint16_t cw = (uint16_t)(5u * scale);
    uint16_t ch = (uint16_t)(7u * scale);

    st7789_set_window(x, y, (uint16_t)(x + cw - 1u), (uint16_t)(y + ch - 1u));

    uint8_t fg_hi = (uint8_t)(fg >> 8);
    uint8_t fg_lo = (uint8_t)(fg & 0xFFu);
    uint8_t bg_hi = (uint8_t)(bg >> 8);
    uint8_t bg_lo = (uint8_t)(bg & 0xFFu);

    (void)spi2_configure(&st7789_spi_cfg);
    dc_cmd();
    cs_low();
    (void)spi2_transfer_byte(0x2Cu, (uint8_t *)0); /* RAMWR */
    (void)spi2_wait_idle();

    dc_data();
    for (uint8_t r = 0u; r < 7u; ++r) {
        uint8_t bits = rows[r];
        for (uint8_t sy = 0u; sy < scale; ++sy) {
            for (uint8_t col = 0u; col < 5u; ++col) {
                uint8_t on = (uint8_t)((bits >> (4u - col)) & 1u);
                uint8_t hi = on ? fg_hi : bg_hi;
                uint8_t lo = on ? fg_lo : bg_lo;
                for (uint8_t sx = 0u; sx < scale; ++sx) {
                    (void)spi2_transfer_byte(hi, (uint8_t *)0);
                    (void)spi2_transfer_byte(lo, (uint8_t *)0);
                }
            }
        }
    }
    (void)spi2_wait_idle();
    cs_high();
}

void st7789_draw_text_centered(const char *text, uint16_t fg, uint16_t bg, uint8_t scale)
{
    if (text == (const char *)0 || scale == 0u) {
        return;
    }

    uint16_t len = 0u;
    while (text[len] != '\0') {
        len++;
    }
    if (len == 0u) {
        return;
    }

    uint16_t char_w = (uint16_t)(5u * scale);
    uint16_t gap_w  = (uint16_t)scale;
    uint16_t total_w = (uint16_t)(len * char_w + (len - 1u) * gap_w);
    uint16_t total_h = (uint16_t)(7u * scale);

    uint16_t x0 = (total_w < ST7789_WIDTH)  ? (uint16_t)((ST7789_WIDTH  - total_w) >> 1) : 0u;
    uint16_t y0 = (total_h < ST7789_HEIGHT) ? (uint16_t)((ST7789_HEIGHT - total_h) >> 1) : 0u;

    uint16_t cx = x0;
    for (uint16_t i = 0u; i < len; ++i) {
        st7789_draw_char_scaled(cx, y0, text[i], fg, bg, scale);
        cx = (uint16_t)(cx + char_w + gap_w);
    }
}
