#ifndef SPI_H
#define SPI_H

#include <stdint.h>

/*
 * Shared STM32F407 SPI2 transport library (AF5 on PB10/PC2/PC3, PCLK1 = 16 MHz).
 * Owns only the SPI2 peripheral and shared SCK/MISO/MOSI lines.
 * Each device driver (ST7789, ADS1220) controls its own CS and control GPIOs.
 */

typedef struct {
    uint8_t cpol;   /* 0 or 1 -> SPI_CR1 bit 1 (CPOL) */
    uint8_t cpha;   /* 0 or 1 -> SPI_CR1 bit 0 (CPHA) */
    uint8_t br_div; /* 0..7   -> SPI_CR1 bits 5:3 (fPCLK1 / 2^(br_div + 1)) */
} spi_config_t;

void spi2_init(void);
int  spi2_configure(const spi_config_t *cfg);
int  spi2_transfer_byte(uint8_t tx, uint8_t *rx_out);
int  spi2_wait_idle(void);

#endif
