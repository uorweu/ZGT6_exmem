/*
 * STM32F407 external-NOR blink payload, entered by an internal bootstrap.
 * Default: PA6 -> 330 ohm resistor -> LED anode; LED cathode -> GND.
 * GPIO port index: A=0, B=1, C=2, ...; verify the pin exists on your board.
 * The bootstrap supplies a valid internal-RAM stack and initialized FSMC.
 * This image has no reset vector or FSMC setup and never returns.
 */
#include <stdint.h>

#ifndef BLINK_GPIO_PORT
#define BLINK_GPIO_PORT 0u
#endif
#ifndef BLINK_LED_PIN
#define BLINK_LED_PIN 6u
#endif
#ifndef BLINK_ACTIVE_LOW
#define BLINK_ACTIVE_LOW 0u
#endif
#ifndef BLINK_CORE_HZ
#define BLINK_CORE_HZ 16000000u
#endif

_Static_assert(BLINK_GPIO_PORT <= 8u, "GPIO port index must be A..I");
_Static_assert(BLINK_LED_PIN <= 15u, "GPIO pin must be 0..15");
_Static_assert(BLINK_ACTIVE_LOW <= 1u, "Polarity must be 0 or 1");
_Static_assert(BLINK_CORE_HZ >= 1000u &&
               BLINK_CORE_HZ / 1000u <= 0x1000000u,
               "1 ms SysTick reload must fit its 24-bit counter");
_Static_assert(BLINK_CORE_HZ % 1000u == 0u,
               "Core clock must be a whole number of kHz");

#define REG32(address) (*(volatile uint32_t *)(uintptr_t)(address))
#define RCC_AHB1ENR    REG32(0x40023830u)
#define GPIO_BASE      (0x40020000u + BLINK_GPIO_PORT * 0x400u)
#define GPIO_MODER     REG32(GPIO_BASE + 0x00u)
#define GPIO_OTYPER    REG32(GPIO_BASE + 0x04u)
#define GPIO_OSPEEDR   REG32(GPIO_BASE + 0x08u)
#define GPIO_PUPDR     REG32(GPIO_BASE + 0x0cu)
#define GPIO_BSRR      REG32(GPIO_BASE + 0x18u)
#define SYSTICK_CTRL   REG32(0xe000e010u)
#define SYSTICK_LOAD   REG32(0xe000e014u)
#define SYSTICK_VAL    REG32(0xe000e018u)
#define LED_BIT        (1u << BLINK_LED_PIN)
#define PIN_FIELD      (3u << (2u * BLINK_LED_PIN))

static void led_write(unsigned on)
{
    /* BSRR low half sets a pin; high half clears it. No ODR read/modify/write. */
    GPIO_BSRR = (on != BLINK_ACTIVE_LOW) ? LED_BIT : LED_BIT << 16;
}

static void delay_ms(unsigned milliseconds)
{
    /* COUNTFLAG clears on read. Clear a previous flag before a fresh delay. */
    (void)SYSTICK_CTRL;
    while (milliseconds-- != 0u) {
        while ((SYSTICK_CTRL & (1u << 16)) == 0u) {
            __asm__ volatile ("nop");
        }
    }
}

/* Linker places this function first: Thumb entry address 0x60000001. */
__attribute__((section(".text.entry"), noreturn))
void blink(void)
{
    /* Standalone polling demo: no interrupt handlers or relocated vectors. */
    __asm__ volatile ("cpsid i" ::: "memory");

    RCC_AHB1ENR |= 1u << BLINK_GPIO_PORT;
    (void)RCC_AHB1ENR; /* Read back after enabling the GPIO clock. */

    led_write(0u); /* Load the inactive output level before enabling output. */
    GPIO_OTYPER &= ~LED_BIT;       /* Push-pull. */
    GPIO_OSPEEDR &= ~PIN_FIELD;    /* Low output speed is enough for an LED. */
    GPIO_PUPDR &= ~PIN_FIELD;      /* No pull-up or pull-down. */
    GPIO_MODER = (GPIO_MODER & ~PIN_FIELD) | (1u << (2u * BLINK_LED_PIN));

    /* 1 ms polling tick from HCLK, with SysTick interrupts disabled. */
    SYSTICK_CTRL = 0u;
    SYSTICK_LOAD = BLINK_CORE_HZ / 1000u - 1u;
    SYSTICK_VAL = 0u;
    SYSTICK_CTRL = (1u << 2) | 1u;

    for (;;) {
        led_write(1u);
        delay_ms(500u);
        led_write(0u);
        delay_ms(500u);
    }
}
