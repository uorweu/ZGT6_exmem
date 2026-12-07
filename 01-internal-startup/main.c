#include <stdint.h>

/* because the startup file startup file will call these function but we will
 * link them with -nostdlib so there will be no function to be return that will
 * cause undefined references so I added these function
 */
void SystemInit(void) {}
void __libc_init_array(void) {}

/* RM0090 Rev 7, page 65: peripheral base addresses. */
#define RCC_BASE 0x40023800u
#define GPIOD_BASE 0x40020C00u
#define GPIOE_BASE 0x40021000u
/* ADDRESS LINES */
#define GPIOF_BASE 0x40021400u
#define GPIOG_BASE 0x40021800u

/* FSMC_BRC1 register control the address and data line */
#define FSMC_REG_BASE 0xA0000000u
#define FSMC_BCR1 (*(volatile uint32_t *)(FSMC_REG_BASE + 0x00u))
#define FSMC_BTR1 (*(volatile uint32_t *)(FSMC_REG_BASE + 0x04u))

/* RCC register offsets: pages 238 and 241. */
/* +0x30: AHB1 peripheral clock enables, including GPIO D/E/F/G. */
#define RCC_AHB1ENR (*(volatile uint32_t *)(RCC_BASE + 0x30u))
/* +0x38: AHB3 peripheral clock enables, including FSMC. */
#define RCC_AHB3ENR (*(volatile uint32_t *)(RCC_BASE + 0x38u))

/* GPIO register offsets: pages 278-283. */
/* +0x00: Pin mode: input, output, alternate function or analog. */
#define GPIOD_MODER (*(volatile uint32_t *)(GPIOD_BASE + 0x00u))
/* +0x04: Output type: push-pull or open-drain. */
#define GPIOD_OTYPER (*(volatile uint32_t *)(GPIOD_BASE + 0x04u))
/* +0x08: Output speed: low, medium, fast or high. */
#define GPIOD_OSPEED (*(volatile uint32_t *)(GPIOD_BASE + 0x08u))
/* +0x0C: Internal pull-up/pull-down selection. */
#define GPIOD_PUPDR (*(volatile uint32_t *)(GPIOD_BASE + 0x0Cu))
/* +0x20: Alternate-function selection for pins PD0-PD7. */
#define GPIOD_AFRL (*(volatile uint32_t *)(GPIOD_BASE + 0x20u))
/* +0x24: Alternate-function selection for pins PD8-PD15. */
#define GPIOD_AFRH (*(volatile uint32_t *)(GPIOD_BASE + 0x24u))

static void gpio_select_af12(uintptr_t gpio_base, unsigned pin) {
  uintptr_t offset;
  if (pin < 8u) {
    offset = 0x20u;
  } else {
    offset = 0x24u;
  }

  volatile uint32_t *afr = (volatile uint32_t *)(gpio_base + offset);
  unsigned shift = (pin % 8u) * 4u;
  /* Replace the selected four-bit field with 1100 (AF12). */

  *afr &= ~(0b1111u << shift);
  *afr |= (0b1100u << shift);

  volatile uint32_t *otyper = (volatile uint32_t *)(gpio_base + 0x04u);
  *otyper &= ~(1u << pin);

  volatile uint32_t *ospeedr = (volatile uint32_t *)(gpio_base + 0x08u);
  unsigned speed_shift = pin * 2u;

  /* OSPEEDR */
  *ospeedr &= ~(0b11u << speed_shift);
  *ospeedr |= (0b01u << speed_shift);

  volatile uint32_t *pupdr = (volatile uint32_t *)(gpio_base + 0x0Cu);
  /* PUPDR */
  *pupdr &= ~(0b11u << speed_shift);
  volatile uint32_t *moder = (volatile uint32_t *)gpio_base;
  /* MODER */
  *moder = (*moder & ~(0b11u << speed_shift)) | (0b10u << speed_shift);
}

void jump(void) {
  __asm__ volatile("cpsid i");
  __asm__ volatile("dsb sy\n\t"
                   "isb sy"
                   :
                   :
                   : "memory");
  // address of the external memory with thumb mode
  ((void (*)(void))0x60000001u)();
  for (;;) {
  }
}

int main(void) {
  /* Clock enables: bits 6:3 = 1111 -> GPIO G/F/E/D enabled. */
  RCC_AHB1ENR |= 0x00000078u;
  /* Clock enable: bit 0 = 1 -> FSMC enabled. */
  RCC_AHB3ENR |= 0x00000001u;

  /* PD4 / FSMC_NOE: active-low Flash and buffer read enable, J3 pin 18. */
  /* OTYPER: bit 4 = 0 -> push-pull output. */
  GPIOD_OTYPER &= ~(0b1u << 4);

  /* AFRL: bits 19:16 = 1100 -> AF12, connecting PD4 to FSMC_NOE. */
  GPIOD_AFRL &= ~(0b1111u << 16);
  GPIOD_AFRL |= (0b1100u << 16);

  /* OSPEEDR: bits 9:8 = 01 -> medium output speed. */
  GPIOD_OSPEED &= ~(0b11u << 8);
  GPIOD_OSPEED |= (0b01u << 8);

  /* PUPDR: bits 9:8 = 00 -> no internal pull-up or pull-down. */
  GPIOD_PUPDR &= ~(0b11u << 8);

  /* MODER: bits 9:8 = 10 -> alternate-function mode; activate PD4 last. */
  GPIOD_MODER &= ~(0b11u << 8);
  GPIOD_MODER |= (0b10u << 8);

  /* PD7 / FSMC_NE1: active-low chip select for both Flash chips, J3 pin 15. */
  /* OTYPER: bit 7 = 0 -> push-pull output. */
  GPIOD_OTYPER &= ~(0b1u << 7);

  /* AFRL: bits 31:28 = 1100 -> AF12, connecting PD7 to FSMC_NE1. */
  GPIOD_AFRL &= ~(0b1111u << 28);
  GPIOD_AFRL |= (0b1100u << 28);

  /* OSPEEDR: bits 15:14 = 01 -> medium output speed. */
  GPIOD_OSPEED &= ~(0b11u << 14);
  GPIOD_OSPEED |= (0b01u << 14);

  /* PUPDR: bits 15:14 = 00 -> no internal pull-up or pull-down. */
  GPIOD_PUPDR &= ~(0b11u << 14);

  /* MODER: bits 15:14 = 10 -> alternate-function mode; activate PD7 last. */
  GPIOD_MODER &= ~(0b11u << 14);
  GPIOD_MODER |= (0b10u << 14);

  /* PD14 / FSMC_D0, J3 pin 46: AFRH bits 27:24 = 1100 (AF12). */
  gpio_select_af12(GPIOD_BASE, 14u);

  /* PD15 / FSMC_D1, J3 pin 45: AFRH bits 31:28 = 1100 (AF12). */
  gpio_select_af12(GPIOD_BASE, 15u);

  /* PD0 / FSMC_D2, J3 pin 22 */
  gpio_select_af12(GPIOD_BASE, 0u);
  gpio_select_af12(GPIOD_BASE, 1u);

  /* port E */
  gpio_select_af12(GPIOE_BASE, 7u);
  gpio_select_af12(GPIOE_BASE, 8u);
  gpio_select_af12(GPIOE_BASE, 9u);
  gpio_select_af12(GPIOE_BASE, 10u);

  /* Upper Flash data bus: AF12 through AFRH on Ports E and D. */
  gpio_select_af12(GPIOE_BASE, 11u); /* PE11 / FSMC_D8,  J2 pin 47 */
  gpio_select_af12(GPIOE_BASE, 12u); /* PE12 / FSMC_D9,  J2 pin 48 */
  gpio_select_af12(GPIOE_BASE, 13u); /* PE13 / FSMC_D10, J2 pin 49 */
  gpio_select_af12(GPIOE_BASE, 14u); /* PE14 / FSMC_D11, J2 pin 50 */
  gpio_select_af12(GPIOE_BASE, 15u); /* PE15 / FSMC_D12, J2 pin 51 */
  gpio_select_af12(GPIOD_BASE, 8u);  /* PD8  / FSMC_D13, J3 pin 52 */
  gpio_select_af12(GPIOD_BASE, 9u);  /* PD9  / FSMC_D14, J3 pin 51 */
  gpio_select_af12(GPIOD_BASE, 10u); /* PD10 / FSMC_D15, J3 pin 50 */

  /* Shared Flash address bus: each AF12 signal goes to both chips. */
  gpio_select_af12(GPIOF_BASE, 0u);  /* PF0  / FSMC_A0,  J2 pin 10 */
  gpio_select_af12(GPIOF_BASE, 1u);  /* PF1  / FSMC_A1,  J2 pin 9 */
  gpio_select_af12(GPIOF_BASE, 2u);  /* PF2  / FSMC_A2,  J2 pin 12 */
  gpio_select_af12(GPIOF_BASE, 3u);  /* PF3  / FSMC_A3,  J2 pin 11 */
  gpio_select_af12(GPIOF_BASE, 4u);  /* PF4  / FSMC_A4,  J2 pin 14 */
  gpio_select_af12(GPIOF_BASE, 5u);  /* PF5  / FSMC_A5,  J2 pin 13 */
  gpio_select_af12(GPIOF_BASE, 12u); /* PF12 / FSMC_A6,  J2 pin 37 */
  gpio_select_af12(GPIOF_BASE, 13u); /* PF13 / FSMC_A7,  J2 pin 38 */
  gpio_select_af12(GPIOF_BASE, 14u); /* PF14 / FSMC_A8,  J2 pin 39 */
  gpio_select_af12(GPIOF_BASE, 15u); /* PF15 / FSMC_A9,  J2 pin 40 */
  gpio_select_af12(GPIOG_BASE, 0u);  /* PG0  / FSMC_A10, J2 pin 41 */
  gpio_select_af12(GPIOG_BASE, 1u);  /* PG1  / FSMC_A11, J2 pin 42 */
  gpio_select_af12(GPIOG_BASE, 2u);  /* PG2  / FSMC_A12, J3 pin 44 */
  gpio_select_af12(GPIOG_BASE, 3u);  /* PG3  / FSMC_A13, J3 pin 43 */
  gpio_select_af12(GPIOG_BASE, 4u);  /* PG4  / FSMC_A14, J3 pin 42 */
  gpio_select_af12(GPIOG_BASE, 5u);  /* PG5  / FSMC_A15, J3 pin 41 */
  gpio_select_af12(GPIOD_BASE, 11u); /* PD11 / FSMC_A16, J3 pin 49 */
  gpio_select_af12(GPIOD_BASE, 12u); /* PD12 / FSMC_A17, J3 pin 48 */
  gpio_select_af12(GPIOD_BASE, 13u); /* PD13 / FSMC_A18, J3 pin 47 */

  /* DATA LINE AND ADDRESS LINE splited */
  /* MUXEN: bit 1 = 0 selects separate address and data pins. */
  FSMC_BCR1 &= ~(1u << 1);
  /* MYTP for NOR FLASH */
  FSMC_BCR1 = (FSMC_BCR1 & ~(0b11u << 2)) | (0b10u << 2);
  /* MWID [5:4] = 01: 16-bit external data bus */
  FSMC_BCR1 = (FSMC_BCR1 & ~(0b11u << 4)) | (0b01u << 4);
  /* MBKEN: bit 0 = 0 keeps NE1 disabled during setup. */
  FSMC_BCR1 &= ~(1u << 0);
  /* FACCEN [6] = 1: enable NOR flash access */
  FSMC_BCR1 |= (1u << 6);
  /* WREN [12] = 0: disable writes to the NOR flash bank */
  FSMC_BCR1 &= ~(1u << 12);
  /* ADDSET [3:0] = 1111: first phase, addres setup */
  FSMC_BTR1 |= 0b1111u;
  /* DATAST [15:8] = 11111111: second phase, data setup */
  FSMC_BTR1 |= (0b11111111u << 8);
  /* MBKEN: bit 0 = 0 keeps NE1 disabled during setup. */
  // FSMC_BCR1 &= ~(1u << 0);
  FSMC_BCR1 |= (1u << 0);

  jump();
}
