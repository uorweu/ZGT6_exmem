#include <stdint.h>

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))
#define RCC_AHB1ENR REG32(0x40023830u)
#define GPIOB_MODER REG32(0x40020400u)
#define GPIOB_OTYPER REG32(0x40020404u)
#define GPIOB_BSRR REG32(0x40020418u)
#define SYSTICK_CTRL REG32(0xe000e010u)
#define SYSTICK_LOAD REG32(0xe000e014u)
#define SYSTICK_VAL REG32(0xe000e018u)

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
    const uint32_t pin = 1u << 9;
    RCC_AHB1ENR |= 1u << 1;
    (void)RCC_AHB1ENR;
    GPIOB_BSRR = pin << 16;
    GPIOB_OTYPER &= ~pin;
    GPIOB_MODER = (GPIOB_MODER & ~(3u << 18)) | (1u << 18);

    /* Half a second at 16 MHz HCLK, polled without a SysTick interrupt. */
    SYSTICK_CTRL = 0u;
    SYSTICK_LOAD = 8000000u - 1u;
    SYSTICK_VAL = 0u;
    SYSTICK_CTRL = (1u << 2) | 1u;

    for (;;) {
        GPIOB_BSRR = pin;
        wait_half_second();
        GPIOB_BSRR = pin << 16;
        wait_half_second();
    }
}
