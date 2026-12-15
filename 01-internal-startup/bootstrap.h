#ifndef BOOTSTRAP_H
#define BOOTSTRAP_H

#include <stdint.h>

#define GPIOD_BASE 0x40020C00u
#define GPIOE_BASE 0x40021000u
#define GPIOG_BASE 0x40021800u
#define FSMC_REG_BASE 0xA0000000u

void gpio_select_af12(uintptr_t gpio_base, unsigned pin);
void fsmc_init_nor(void);
_Noreturn void jump(void);

#endif
