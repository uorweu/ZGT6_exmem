#ifndef ADS1220_H
#define ADS1220_H

#include <stdint.h>

#define ADS1220_CFG_REG0 0x0Eu
#define ADS1220_CFG_REG1 0x04u
#define ADS1220_CFG_REG2 0x50u
#define ADS1220_CFG_REG3 0x00u

void    ads1220_init(void);
void    ads1220_reset(void);
void    ads1220_write_regs(const uint8_t regs[4]);
void    ads1220_read_regs(uint8_t out[4]);
void    ads1220_start(void);
int     ads1220_check_connection(uint8_t readback[4]);
int     ads1220_drdy_is_low(void);
int ads1220_read_sample(int32_t *sample);
int32_t ads1220_read_raw(void);

#endif
