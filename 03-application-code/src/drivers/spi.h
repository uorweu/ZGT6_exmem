#ifndef SPI_H
#define SPI_H

#include <stdint.h>

typedef struct {
    uint8_t cpol;
    uint8_t cpha;
    uint8_t br_div;
} spi_config_t;

void spi2_init(void);
int  spi2_configure(const spi_config_t *cfg);
int  spi2_transfer_byte(uint8_t tx, uint8_t *rx_out);
uint32_t spi2_tx_sequence(void);
void spi2_abort(void);
int spi2_write_pixels(const uint8_t *bytes, uint32_t length);
int spi2_write_pixel_repeat(uint8_t hi, uint8_t lo, uint32_t count);
int  spi2_wait_idle(void);

#endif
