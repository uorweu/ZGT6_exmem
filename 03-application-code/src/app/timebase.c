#include "timebase.h"

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

#define RCC_APB1ENR REG32(0x40023840u)

#define TIM2_BASE 0x40000000u
#define TIM2_CR1  REG32(TIM2_BASE + 0x00u)
#define TIM2_EGR  REG32(TIM2_BASE + 0x14u)
#define TIM2_CNT  REG32(TIM2_BASE + 0x24u)
#define TIM2_PSC  REG32(TIM2_BASE + 0x28u)
#define TIM2_ARR  REG32(TIM2_BASE + 0x2Cu)

#define RCC_APB1ENR_TIM2EN (1u << 0)
#define TIM_CR1_CEN        (1u << 0)
#define TIM_EGR_UG         (1u << 0)

void timebase_init(void)
{

    RCC_APB1ENR |= RCC_APB1ENR_TIM2EN;
    (void)RCC_APB1ENR;

    TIM2_CR1 = 0u;
    TIM2_PSC = 16u - 1u;
    TIM2_ARR = 0xFFFFFFFFu;
    TIM2_CNT = 0u;

    TIM2_EGR = TIM_EGR_UG;
    TIM2_CNT = 0u;
    TIM2_CR1 = TIM_CR1_CEN;
}

uint32_t timebase_now_us(void)
{
    return TIM2_CNT;
}

uint32_t timebase_elapsed_us(uint32_t start_us, uint32_t now_us)
{

    return (uint32_t)(now_us - start_us);
}
