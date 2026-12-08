#include <stdint.h>

#include "ads1220.h"
#include "spi.h"
#include "st7789.h"

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))
#define RCC_AHB1ENR  REG32(0x40023830u)
#define GPIOE_MODER  REG32(0x40021000u)
#define GPIOE_OTYPER REG32(0x40021004u)
#define GPIOE_BSRR   REG32(0x40021018u)
#define SYSTICK_CTRL REG32(0xE000E010u)
#define SYSTICK_LOAD REG32(0xE000E014u)
#define SYSTICK_VAL  REG32(0xE000E018u)

uint32_t target_count = 30;
uint32_t pills_counted;

static const char hex_digits[16] = {
    '0', '1', '2', '3', '4', '5', '6', '7',
    '8', '9', 'A', 'B', 'C', 'D', 'E', 'F'
};

static void format_4bytes_hex(const uint8_t regs[4], char out[12])
{
    /* Formats "XX XX XX XX" (11 chars + NUL) without libc. */
    uint32_t pos = 0u;
    for (uint32_t i = 0u; i < 4u; ++i) {
        out[pos++] = hex_digits[(regs[i] >> 4) & 0xFu];
        out[pos++] = hex_digits[regs[i] & 0xFu];
        if (i < 3u) {
            out[pos++] = ' ';
        }
    }
    out[pos] = '\0';
}

static void format_signed_raw(int32_t val, char out[10])
{
    /* Formats "+0000000" / "-0000000" (8 chars + NUL) without division/libgcc. */
    static const uint32_t powers[7] = {
        1000000u, 100000u, 10000u, 1000u, 100u, 10u, 1u
    };
    uint32_t mag;
    if (val < 0) {
        out[0] = '-';
        mag = (uint32_t)(-(val + 1)) + 1u;
    } else {
        out[0] = '+';
        mag = (uint32_t)val;
    }
    if (mag > 9999999u) {
        mag = 9999999u;
    }
    for (uint32_t i = 0u; i < 7u; ++i) {
        uint8_t d = 0u;
        uint32_t p = powers[i];
        while (mag >= p) {
            mag -= p;
            d++;
        }
        out[1u + i] = (char)('0' + d);
    }
    out[8] = '\0';
}

static void start_half_second_timer(void)
{
    SYSTICK_CTRL = 0u;
    SYSTICK_LOAD = 8000000u - 1u; /* 0.5 s at 16 MHz HCLK */
    SYSTICK_VAL  = 0u;
    SYSTICK_CTRL = (1u << 2) | 1u;
}

static void wait_half_second(void)
{
    (void)SYSTICK_CTRL;
    while ((SYSTICK_CTRL & (1u << 16)) == 0u) {
    }
}

void program(void)
{
    /* Configure PE1 as push-pull output without disturbing FSMC PE7..PE15. */
    const uint32_t pin = 1u << 1;
    RCC_AHB1ENR |= 1u << 4; /* GPIOEEN */
    (void)RCC_AHB1ENR;
    GPIOE_BSRR = pin << 16;
    GPIOE_OTYPER &= ~pin;
    GPIOE_MODER = (GPIOE_MODER & ~(3u << 2)) | (1u << 2);

    /* Bring up shared SPI2; park ADC_CS HIGH before touching ST7789. */
    spi2_init();
    ads1220_init();
    st7789_init(); /* Mode 0 @ 4 MHz, rotated 90 degrees clockwise (MADCTL=0x60) */

    /* White background + yellow "HI!" near the top (rotated 90 deg CW). */
    st7789_clear(ST7789_WHITE);
    st7789_draw_text_centered(20u, "HI!", ST7789_YELLOW, ST7789_WHITE, 5u);

    /* Check ADS1220 over SPI2 Mode 1 (WREG 0E 04 50 00 -> RREG verify). */
    uint8_t regs[4];
    int adc_ok = ads1220_check_connection(regs);
    char hex_buf[12];
    format_4bytes_hex(regs, hex_buf);

    if (adc_ok) {
        st7789_draw_text_centered(84u,  "ADC OK", ST7789_GREEN, ST7789_WHITE, 4u);
        st7789_draw_text_centered(126u, hex_buf,  ST7789_BLACK, ST7789_WHITE, 3u);
    } else {
        st7789_draw_text_centered(84u,  "ADC NO", ST7789_RED,   ST7789_WHITE, 4u);
        st7789_draw_text_centered(126u, hex_buf,  ST7789_BLACK, ST7789_WHITE, 3u);
    }

    start_half_second_timer();

    for (;;) {
        GPIOE_BSRR = pin;
        if (adc_ok) {
            /* Read live 24-bit raw bridge sample and display on bottom row. */
            int32_t raw = ads1220_read_raw();
            char raw_buf[10];
            format_signed_raw(raw, raw_buf);
            st7789_draw_text_centered(176u, raw_buf, ST7789_BLUE, ST7789_WHITE, 3u);
        }
        wait_half_second();

        GPIOE_BSRR = pin << 16;
        wait_half_second();
    }
}
