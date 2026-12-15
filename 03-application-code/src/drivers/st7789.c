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

#define PIN_CS  (1u << 1)
#define PIN_DC  (1u << 2)
#define PIN_RST (1u << 3)
#define PIN_BL  (1u << 4)

static spi_config_t st7789_spi_cfg = {
    .cpol   = 0u,
    .cpha   = 0u,
    .br_div = 1u,
};

static uint16_t st7789_x_off = ST7789_X_OFFSET;
static uint16_t st7789_y_off = ST7789_Y_OFFSET;

static void delay_ms(uint32_t ms)
{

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

static int st7789_write_cmd_data(uint8_t cmd, const uint8_t *data, uint32_t len)
{
    if (spi2_configure(&st7789_spi_cfg) != 0) { return -1; }
    dc_cmd();
    cs_low();
    int rc = spi2_transfer_byte(cmd, (uint8_t *)0);
    if (rc == 0) { rc = spi2_wait_idle(); }
    if (len && rc == 0) {
        dc_data();
        for (uint32_t i = 0u; i < len && rc == 0; ++i) {
            rc = spi2_transfer_byte(data[i], (uint8_t *)0);
        }
        if (rc == 0) { rc = spi2_wait_idle(); }
    }
    cs_high();
    if (rc != 0) { spi2_abort(); }
    return rc;
}

static void st7789_write_cmd(uint8_t cmd)
{
    (void)st7789_write_cmd_data(cmd, (const uint8_t *)0, 0u);
}

static int st7789_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    uint16_t cx0 = (uint16_t)(x0 + st7789_x_off);
    uint16_t cx1 = (uint16_t)(x1 + st7789_x_off);
    uint16_t cy0 = (uint16_t)(y0 + st7789_y_off);
    uint16_t cy1 = (uint16_t)(y1 + st7789_y_off);

    uint8_t col_args[4];
    col_args[0] = (uint8_t)(cx0 >> 8);
    col_args[1] = (uint8_t)(cx0 & 0xFFu);
    col_args[2] = (uint8_t)(cx1 >> 8);
    col_args[3] = (uint8_t)(cx1 & 0xFFu);
    if (st7789_write_cmd_data(0x2Au, col_args, 4u) != 0) { return -1; }

    uint8_t row_args[4];
    row_args[0] = (uint8_t)(cy0 >> 8);
    row_args[1] = (uint8_t)(cy0 & 0xFFu);
    row_args[2] = (uint8_t)(cy1 >> 8);
    row_args[3] = (uint8_t)(cy1 & 0xFFu);
    return st7789_write_cmd_data(0x2Bu, row_args, 4u);
}

void st7789_set_rotation(uint8_t rot)
{
    uint8_t madctl = 0x00u;
    switch (rot & 3u) {
        case 1u:
            madctl = 0x60u;
            st7789_x_off = 0u;
            st7789_y_off = 0u;
            break;
        case 2u:
            madctl = 0xC0u;
            st7789_x_off = 0u;
            st7789_y_off = 80u;
            break;
        case 3u:
            madctl = 0xA0u;
            st7789_x_off = 80u;
            st7789_y_off = 0u;
            break;
        default:
            madctl = 0x00u;
            st7789_x_off = 0u;
            st7789_y_off = 0u;
            break;
    }
    st7789_write_cmd_data(0x36u, &madctl, 1u);
}

void st7789_init_mode(uint8_t cpol, uint8_t cpha)
{
    st7789_spi_cfg.cpol   = cpol;
    st7789_spi_cfg.cpha   = cpha;
    st7789_spi_cfg.br_div = 1u;

    RCC_AHB1ENR |= (1u << 0);
    (void)RCC_AHB1ENR;

    GPIOA_BSRR = PIN_CS | PIN_DC | PIN_RST | (PIN_BL << 16);

    uint32_t pins_mask = PIN_CS | PIN_DC | PIN_RST | PIN_BL;
    uint32_t field_mask = (3u << 2) | (3u << 4) | (3u << 6) | (3u << 8);
    GPIOA_OTYPER &= ~pins_mask;
    GPIOA_OSPEED  = (GPIOA_OSPEED & ~field_mask)
                  | (2u << 2) | (2u << 4) | (2u << 6) | (2u << 8);
    GPIOA_PUPDR  &= ~field_mask;
    GPIOA_MODER   = (GPIOA_MODER  & ~field_mask)
                  | (1u << 2) | (1u << 4) | (1u << 6) | (1u << 8);

    (void)spi2_configure(&st7789_spi_cfg);

    GPIOA_BSRR = PIN_RST << 16;
    delay_ms(20u);
    GPIOA_BSRR = PIN_RST;
    delay_ms(120u);

    st7789_write_cmd(0x01u);
    delay_ms(150u);

    st7789_write_cmd(0x11u);
    delay_ms(120u);

    uint8_t colmod = 0x55u;
    st7789_write_cmd_data(0x3Au, &colmod, 1u);
    delay_ms(10u);

    st7789_set_rotation(1u);

    st7789_write_cmd(0x21u);
    delay_ms(10u);

    st7789_write_cmd(0x13u);
    delay_ms(10u);

    st7789_write_cmd(0x29u);
    delay_ms(20u);

    GPIOA_BSRR = PIN_BL;
}

void st7789_init(void)
{
    st7789_init_mode(0u, 0u);
}

static int begin_pixels(uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
    if (st7789_set_window(x, y, x + w - 1u, y + h - 1u) != 0) {
        spi2_abort();
        return -1;
    }
    dc_cmd();
    cs_low();
    if (spi2_transfer_byte(0x2Cu, (uint8_t *)0) != 0 || spi2_wait_idle() != 0) {
        cs_high();
        spi2_abort();
        return -1;
    }
    dc_data();
    return 0;
}

void st7789_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
    if (w == 0u || h == 0u) {
        return;
    }

    if (begin_pixels(x, y, w, h) != 0) { return; }
    int rc = spi2_write_pixel_repeat((uint8_t)(color >> 8), (uint8_t)color, (uint32_t)w * h);
    cs_high();
    if (rc != 0) { spi2_abort(); }
}

void st7789_clear(uint16_t color)
{
    st7789_fill_rect(0u, 0u, ST7789_WIDTH, ST7789_HEIGHT, color);
}

typedef struct {
    char ch;
    uint8_t rows[7];
} glyph_entry_t;

static const glyph_entry_t font_table[] = {
    {'0', {0x0Eu, 0x11u, 0x13u, 0x15u, 0x19u, 0x11u, 0x0Eu}},
    {'1', {0x04u, 0x0Cu, 0x04u, 0x04u, 0x04u, 0x04u, 0x0Eu}},
    {'2', {0x0Eu, 0x11u, 0x01u, 0x06u, 0x08u, 0x10u, 0x1Fu}},
    {'3', {0x1Fu, 0x02u, 0x04u, 0x02u, 0x01u, 0x11u, 0x0Eu}},
    {'4', {0x02u, 0x06u, 0x0Au, 0x12u, 0x1Fu, 0x02u, 0x02u}},
    {'5', {0x1Fu, 0x10u, 0x1Eu, 0x01u, 0x01u, 0x11u, 0x0Eu}},
    {'6', {0x06u, 0x08u, 0x10u, 0x1Eu, 0x11u, 0x11u, 0x0Eu}},
    {'7', {0x1Fu, 0x01u, 0x02u, 0x04u, 0x08u, 0x08u, 0x08u}},
    {'8', {0x0Eu, 0x11u, 0x11u, 0x0Eu, 0x11u, 0x11u, 0x0Eu}},
    {'9', {0x0Eu, 0x11u, 0x11u, 0x0Fu, 0x01u, 0x02u, 0x0Cu}},
    {'A', {0x0Eu, 0x11u, 0x11u, 0x1Fu, 0x11u, 0x11u, 0x11u}},
    {'B', {0x1Eu, 0x11u, 0x11u, 0x1Eu, 0x11u, 0x11u, 0x1Eu}},
    {'C', {0x0Eu, 0x11u, 0x10u, 0x10u, 0x10u, 0x11u, 0x0Eu}},
    {'D', {0x1Cu, 0x12u, 0x11u, 0x11u, 0x11u, 0x12u, 0x1Cu}},
    {'E', {0x1Fu, 0x10u, 0x10u, 0x1Eu, 0x10u, 0x10u, 0x1Fu}},
    {'F', {0x1Fu, 0x10u, 0x10u, 0x1Eu, 0x10u, 0x10u, 0x10u}},
    {'G', {0x0Eu, 0x11u, 0x10u, 0x17u, 0x11u, 0x11u, 0x0Fu}},
    {'H', {0x11u, 0x11u, 0x11u, 0x1Fu, 0x11u, 0x11u, 0x11u}},
    {'I', {0x1Fu, 0x04u, 0x04u, 0x04u, 0x04u, 0x04u, 0x1Fu}},
    {'J', {0x07u, 0x02u, 0x02u, 0x02u, 0x12u, 0x12u, 0x0Cu}},
    {'K', {0x11u, 0x12u, 0x14u, 0x18u, 0x14u, 0x12u, 0x11u}},
    {'L', {0x10u, 0x10u, 0x10u, 0x10u, 0x10u, 0x10u, 0x1Fu}},
    {'M', {0x11u, 0x1Bu, 0x15u, 0x15u, 0x11u, 0x11u, 0x11u}},
    {'N', {0x11u, 0x19u, 0x15u, 0x13u, 0x11u, 0x11u, 0x11u}},
    {'O', {0x0Eu, 0x11u, 0x11u, 0x11u, 0x11u, 0x11u, 0x0Eu}},
    {'P', {0x1Eu, 0x11u, 0x11u, 0x1Eu, 0x10u, 0x10u, 0x10u}},
    {'Q', {0x0Eu, 0x11u, 0x11u, 0x11u, 0x15u, 0x12u, 0x0Du}},
    {'R', {0x1Eu, 0x11u, 0x11u, 0x1Eu, 0x14u, 0x12u, 0x11u}},
    {'S', {0x0Fu, 0x10u, 0x10u, 0x0Eu, 0x01u, 0x01u, 0x1Eu}},
    {'T', {0x1Fu, 0x04u, 0x04u, 0x04u, 0x04u, 0x04u, 0x04u}},
    {'U', {0x11u, 0x11u, 0x11u, 0x11u, 0x11u, 0x11u, 0x0Eu}},
    {'V', {0x11u, 0x11u, 0x11u, 0x11u, 0x11u, 0x0Au, 0x04u}},
    {'W', {0x11u, 0x11u, 0x11u, 0x15u, 0x15u, 0x1Bu, 0x11u}},
    {'X', {0x11u, 0x11u, 0x0Au, 0x04u, 0x0Au, 0x11u, 0x11u}},
    {'Y', {0x11u, 0x11u, 0x0Au, 0x04u, 0x04u, 0x04u, 0x04u}},
    {'Z', {0x1Fu, 0x01u, 0x02u, 0x04u, 0x08u, 0x10u, 0x1Fu}},
    {'!', {0x04u, 0x04u, 0x04u, 0x04u, 0x04u, 0x00u, 0x04u}},
    {':', {0x00u, 0x04u, 0x04u, 0x00u, 0x04u, 0x04u, 0x00u}},
    {'.', {0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x0Cu, 0x0Cu}},
    {'/', {0x01u, 0x02u, 0x02u, 0x04u, 0x08u, 0x08u, 0x10u}},
    {'+', {0x00u, 0x04u, 0x04u, 0x1Fu, 0x04u, 0x04u, 0x00u}},
    {'-', {0x00u, 0x00u, 0x00u, 0x1Fu, 0x00u, 0x00u, 0x00u}},
    {' ', {0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u}},
};

static const uint8_t *lookup_glyph(char c)
{
    if (c >= 'a' && c <= 'z') {
        c = (char)(c - ('a' - 'A'));
    }
    uint32_t count = (uint32_t)(sizeof(font_table) / sizeof(font_table[0]));
    for (uint32_t i = 0u; i < count; ++i) {
        if (font_table[i].ch == c) {
            return font_table[i].rows;
        }
    }
    return font_table[count - 1u].rows;
}

int st7789_draw_glyph_row(uint16_t x, uint16_t y, char c, uint16_t fg,
                          uint16_t bg, uint8_t scale, uint8_t row)
{
    uint8_t pixels[50];
    if (scale == 0u || scale > 5u || row >= 7u * scale) { return -1; }
    uint8_t bits = lookup_glyph(c)[row / scale];
    uint32_t n = 0u;
    for (uint8_t col = 0u; col < 5u; ++col) {
        uint16_t color = (bits & (16u >> col)) ? fg : bg;
        for (uint8_t i = 0u; i < scale; ++i) {
            pixels[n++] = (uint8_t)(color >> 8);
            pixels[n++] = (uint8_t)color;
        }
    }
    if (begin_pixels(x, y + row, 5u * scale, 1u) != 0) { return -1; }
    int rc = spi2_write_pixels(pixels, n);
    cs_high();
    if (rc != 0) { spi2_abort(); }
    return rc;
}

void st7789_draw_char_scaled(uint16_t x, uint16_t y, char c, uint16_t fg, uint16_t bg, uint8_t scale)
{
    if (scale > 5u) {
        const uint8_t *rows = lookup_glyph(c);
        for (uint8_t r = 0u; r < 7u; ++r) {
            for (uint8_t col = 0u; col < 5u; ++col) {
                uint16_t color = (rows[r] & (16u >> col)) ? fg : bg;
                st7789_fill_rect(x + scale * col, y + scale * r, scale, scale, color);
            }
        }
        return;
    }
    for (uint8_t row = 0u; row < 7u * scale; ++row) {
        if (st7789_draw_glyph_row(x, y, c, fg, bg, scale, row) != 0) { return; }
    }
}

void st7789_draw_text(uint16_t x, uint16_t y, const char *text, uint16_t fg, uint16_t bg, uint8_t scale)
{
    if (text == (const char *)0 || scale == 0u) {
        return;
    }
    uint16_t step = (uint16_t)(6u * scale);
    uint16_t cx = x;
    for (uint16_t i = 0u; text[i] != '\0'; ++i) {
        st7789_draw_char_scaled(cx, y, text[i], fg, bg, scale);
        cx = (uint16_t)(cx + step);
    }
}

void st7789_draw_text_centered(uint16_t y, const char *text, uint16_t fg, uint16_t bg, uint8_t scale)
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

    uint16_t char_w  = (uint16_t)(5u * scale);
    uint16_t gap_w   = (uint16_t)scale;
    uint16_t total_w = (uint16_t)(len * char_w + (len - 1u) * gap_w);
    uint16_t x0      = (total_w < ST7789_WIDTH) ? (uint16_t)((ST7789_WIDTH - total_w) >> 1) : 0u;

    st7789_draw_text(x0, y, text, fg, bg, scale);
}
