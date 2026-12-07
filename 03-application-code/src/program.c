#include <stdint.h>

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

static void wait_half_second(void)
{
    /* COUNTFLAG is set on wrap and cleared when CTRL is read. */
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

    /* Bring up shared SPI2 transport and ST7789 TFT display. */
    spi2_init();
    st7789_init();

    /* White background with large yellow "HI!" centered on 240x240 screen. */
    st7789_clear(ST7789_WHITE);
    st7789_draw_text_centered("HI!", ST7789_YELLOW, ST7789_WHITE, 8u);

    /* Half a second at 16 MHz HCLK, polled without a SysTick interrupt. */
    SYSTICK_CTRL = 0u;
    SYSTICK_LOAD = 8000000u - 1u;
    SYSTICK_VAL  = 0u;
    SYSTICK_CTRL = (1u << 2) | 1u;

    for (;;) {
        GPIOE_BSRR = pin;
        wait_half_second();
        GPIOE_BSRR = pin << 16;
        wait_half_second();
    }
}
