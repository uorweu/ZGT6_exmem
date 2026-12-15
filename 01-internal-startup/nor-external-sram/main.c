#include "bootstrap.h"

#define FSMC_BCR2 (*(volatile uint32_t *)(FSMC_REG_BASE + 0x08u))
#define FSMC_BTR2 (*(volatile uint32_t *)(FSMC_REG_BASE + 0x0Cu))

int main(void) {
  /* External SRAM booting */
  fsmc_init_nor();

  /* NE2 (0x64000000): 16-bit asynchronous SRAM, separate address/data,
   * writes enabled (WREN), and bank disabled until the pins and timing are set. */
  FSMC_BCR2 = (1u << 12) | (1u << 4);
  gpio_select_af12(GPIOD_BASE, 5u); /* PD5 / FSMC_NWE */
  gpio_select_af12(GPIOE_BASE, 0u); /* PE0 / FSMC_NBL0 */
  gpio_select_af12(GPIOE_BASE, 1u); /* PE1 / FSMC_NBL1 */
  gpio_select_af12(GPIOG_BASE, 9u); /* PG9 / FSMC_NE2 */

  /* Tuned breadboard SRAM timing at 16 MHz HCLK (verified 0 errors / 40 KB at 6 HCLK):
   * ADDSET = 2 (125 ns), DATAST = 3 (187.5 ns), BUSTURN = 1 (62.5 ns). */
  FSMC_BTR2 = 0x00010302u;
  FSMC_BCR2 |= (1u << 0); /* MBKEN */

  jump();
}
