#ifndef ADS1220_H
#define ADS1220_H

#include <stdint.h>

/*
 * TI ADS1220 24-bit ADC driver over shared SPI2 (SPI Mode 1: CPOL=0, CPHA=1).
 * Control GPIOs on DevEBox header J2:
 *   PC0 (J2.19) -> ADC_CS   (active LOW, 10k pull-up to 3V3)
 *   PC1 (J2.22) -> ADC_DRDY (active LOW input, optional)
 */

/* Expected configuration registers for ratiometric 4-wire load cell (SBAS501):
 *   Reg 0 = 0x0E: MUX=AIN0-AIN1, PGA_GAIN=128, PGA enabled
 *   Reg 1 = 0x04: DR=20 SPS, Normal mode, Continuous conversion
 *   Reg 2 = 0x50: VREF=REFP0/REFN0, 50/60 Hz FIR rejection, PSW=0, IDAC=off
 *   Reg 3 = 0x00: IDACs off, DRDYM=0
 */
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
int32_t ads1220_read_raw(void);

#endif
