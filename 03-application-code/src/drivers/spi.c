#include "spi.h"

/* RM0090 Rev 7, pp. 65, 67: peripheral base addresses. */
#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

#define RCC_BASE    0x40023800u
#define GPIOB_BASE  0x40020400u
#define GPIOC_BASE  0x40020800u
#define SPI2_BASE   0x40003800u

/* RM0090 Rev 7, Sections 6.3.10 (pp. 178-179) and 6.3.13 (pp. 181-183). */
#define RCC_AHB1ENR REG32(RCC_BASE + 0x30u)
#define RCC_APB1ENR REG32(RCC_BASE + 0x40u)

/* RM0090 Rev 7, Sections 8.4.1-8.4.4, 8.4.9-8.4.10 (pp. 278-283). */
#define GPIOB_MODER   REG32(GPIOB_BASE + 0x00u)
#define GPIOB_OTYPER  REG32(GPIOB_BASE + 0x04u)
#define GPIOB_OSPEEDR REG32(GPIOB_BASE + 0x08u)
#define GPIOB_PUPDR   REG32(GPIOB_BASE + 0x0Cu)
#define GPIOB_AFRH    REG32(GPIOB_BASE + 0x24u)

#define GPIOC_MODER   REG32(GPIOC_BASE + 0x00u)
#define GPIOC_OTYPER  REG32(GPIOC_BASE + 0x04u)
#define GPIOC_OSPEEDR REG32(GPIOC_BASE + 0x08u)
#define GPIOC_PUPDR   REG32(GPIOC_BASE + 0x0Cu)
#define GPIOC_AFRL    REG32(GPIOC_BASE + 0x20u)

/* RM0090 Rev 7, Sections 28.5.1-28.5.4 (pp. 901-906). */
#define SPI2_CR1 REG32(SPI2_BASE + 0x00u)
#define SPI2_CR2 REG32(SPI2_BASE + 0x04u)
#define SPI2_SR  REG32(SPI2_BASE + 0x08u)
#define SPI2_DR  REG32(SPI2_BASE + 0x0Cu)

#define SPI_CR1_CPHA (1u << 0)
#define SPI_CR1_CPOL (1u << 1)
#define SPI_CR1_MSTR (1u << 2)
#define SPI_CR1_SPE  (1u << 6)
#define SPI_CR1_SSI  (1u << 8)
#define SPI_CR1_SSM  (1u << 9)

#define SPI_SR_RXNE  (1u << 0)
#define SPI_SR_TXE   (1u << 1)
#define SPI_SR_BSY   (1u << 7)

#define SPI2_POLL_LIMIT 100000u

void spi2_init(void)
{
    /* Enable GPIOB (bit 1) and GPIOC (bit 2) clocks without altering FSMC ports. */
    RCC_AHB1ENR |= (1u << 1) | (1u << 2);
    (void)RCC_AHB1ENR;

    /* Enable SPI2 clock on APB1 (bit 14). */
    RCC_APB1ENR |= (1u << 14);
    (void)RCC_APB1ENR;

    /* PB10 (J2.54) -> SPI2_SCK (AF5, DS8626 Rev 12 Table 9 p. 65). */
    GPIOB_AFRH    = (GPIOB_AFRH    & ~(0xFu << 8))  | (5u << 8);
    GPIOB_OTYPER &= ~(1u << 10);
    GPIOB_OSPEEDR = (GPIOB_OSPEEDR & ~(3u   << 20)) | (2u << 20);
    GPIOB_PUPDR  &= ~(3u << 20);
    GPIOB_MODER   = (GPIOB_MODER   & ~(3u   << 20)) | (2u << 20);

    /* PC2 (J2.21) -> SPI2_MISO (AF5), PC3 (J2.24) -> SPI2_MOSI (AF5, p. 66). */
    GPIOC_AFRL    = (GPIOC_AFRL    & ~((0xFu << 8) | (0xFu << 12)))
                  | ((5u << 8) | (5u << 12));
    GPIOC_OTYPER &= ~((1u << 2) | (1u << 3));
    GPIOC_OSPEEDR = (GPIOC_OSPEEDR & ~((3u << 4) | (3u << 6)))
                  | ((2u << 4) | (2u << 6));
    GPIOC_PUPDR  &= ~((3u << 4) | (3u << 6));
    GPIOC_MODER   = (GPIOC_MODER   & ~((3u << 4) | (3u << 6)))
                  | ((2u << 4) | (2u << 6));

    /* Keep SPI2 disabled until a device driver calls spi2_configure(). */
    SPI2_CR1 = 0u;
    SPI2_CR2 = 0u;
}

int spi2_wait_idle(void)
{
    uint32_t limit = SPI2_POLL_LIMIT;
    while (((SPI2_SR & SPI_SR_TXE) == 0u) || ((SPI2_SR & SPI_SR_BSY) != 0u)) {
        if (--limit == 0u) {
            return -1;
        }
    }
    return 0;
}

int spi2_configure(const spi_config_t *cfg)
{
    if (cfg == (const spi_config_t *)0) {
        return -1;
    }

    if ((SPI2_CR1 & SPI_CR1_SPE) != 0u) {
        if (spi2_wait_idle() != 0) {
            return -1;
        }
        SPI2_CR1 &= ~SPI_CR1_SPE;
    }

    /* Master, software NSS high (SSM=1, SSI=1), 8-bit (DFF=0), MSB first. */
    uint32_t cr1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI
                 | (((uint32_t)(cfg->br_div & 7u)) << 3);
    if (cfg->cpol != 0u) {
        cr1 |= SPI_CR1_CPOL;
    }
    if (cfg->cpha != 0u) {
        cr1 |= SPI_CR1_CPHA;
    }

    SPI2_CR2 = 0u;
    SPI2_CR1 = cr1;
    SPI2_CR1 |= SPI_CR1_SPE;

    /* Clear any stale RXNE/OVR state before the next transaction. */
    (void)SPI2_DR;
    (void)SPI2_SR;
    return 0;
}

int spi2_transfer_byte(uint8_t tx, uint8_t *rx_out)
{
    uint32_t limit = SPI2_POLL_LIMIT;
    while ((SPI2_SR & SPI_SR_TXE) == 0u) {
        if (--limit == 0u) {
            return -1;
        }
    }

    SPI2_DR = (uint32_t)tx;

    /* Always wait for and drain RXNE so OVR never latches on write-only slaves. */
    limit = SPI2_POLL_LIMIT;
    while ((SPI2_SR & SPI_SR_RXNE) == 0u) {
        if (--limit == 0u) {
            return -1;
        }
    }

    uint8_t rx = (uint8_t)SPI2_DR;
    if (rx_out != (uint8_t *)0) {
        *rx_out = rx;
    }
    return 0;
}
