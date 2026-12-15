#include "ads1220.h"
#include "spi.h"

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))

#define RCC_AHB1ENR  REG32(0x40023830u)
#define GPIOC_BASE   0x40020800u
#define GPIOC_MODER  REG32(GPIOC_BASE + 0x00u)
#define GPIOC_OTYPER REG32(GPIOC_BASE + 0x04u)
#define GPIOC_OSPEED REG32(GPIOC_BASE + 0x08u)
#define GPIOC_PUPDR  REG32(GPIOC_BASE + 0x0Cu)
#define GPIOC_IDR    REG32(GPIOC_BASE + 0x10u)
#define GPIOC_BSRR   REG32(GPIOC_BASE + 0x18u)

#define SYSTICK_CTRL REG32(0xE000E010u)
#define SYSTICK_LOAD REG32(0xE000E014u)
#define SYSTICK_VAL  REG32(0xE000E018u)

#define PIN_ADC_CS   (1u << 0)
#define PIN_ADC_DRDY (1u << 1)

#define ADS1220_CMD_RESET 0x06u
#define ADS1220_CMD_START 0x08u
#define ADS1220_CMD_RDATA 0x10u
#define ADS1220_CMD_RREG4 0x23u
#define ADS1220_CMD_WREG4 0x43u

static const spi_config_t ads1220_spi_cfg = {
    .cpol   = 0u,
    .cpha   = 1u,
    .br_div = 3u,
};

static void adc_delay_ms(uint32_t ms)
{
    SYSTICK_CTRL = 0u;
    SYSTICK_LOAD = 16000u - 1u;
    SYSTICK_VAL  = 0u;
    SYSTICK_CTRL = (1u << 2) | 1u;

    for (uint32_t i = 0u; i < ms; ++i) {
        (void)SYSTICK_CTRL;
        while ((SYSTICK_CTRL & (1u << 16)) == 0u) {
        }
    }
}

static void adc_cs_low(void)  { GPIOC_BSRR = PIN_ADC_CS << 16; }
static void adc_cs_high(void) { GPIOC_BSRR = PIN_ADC_CS; }

void ads1220_init(void)
{

    RCC_AHB1ENR |= (1u << 2);
    (void)RCC_AHB1ENR;

    GPIOC_BSRR = PIN_ADC_CS;

    GPIOC_OTYPER &= ~PIN_ADC_CS;
    GPIOC_OSPEED  = (GPIOC_OSPEED & ~(3u << 0)) | (2u << 0);
    GPIOC_PUPDR  &= ~(3u << 0);
    GPIOC_MODER   = (GPIOC_MODER  & ~(3u << 0)) | (1u << 0);

    GPIOC_MODER  &= ~(3u << 2);
    GPIOC_PUPDR   = (GPIOC_PUPDR & ~(3u << 2)) | (1u << 2);
}

void ads1220_reset(void)
{
    (void)spi2_configure(&ads1220_spi_cfg);
    adc_cs_low();
    (void)spi2_transfer_byte(ADS1220_CMD_RESET, (uint8_t *)0);
    (void)spi2_wait_idle();
    adc_cs_high();

    adc_delay_ms(2u);
}

void ads1220_write_regs(const uint8_t regs[4])
{
    (void)spi2_configure(&ads1220_spi_cfg);
    adc_cs_low();
    (void)spi2_transfer_byte(ADS1220_CMD_WREG4, (uint8_t *)0);
    for (uint32_t i = 0u; i < 4u; ++i) {
        (void)spi2_transfer_byte(regs[i], (uint8_t *)0);
    }
    (void)spi2_wait_idle();
    adc_cs_high();
}

void ads1220_read_regs(uint8_t out[4])
{
    (void)spi2_configure(&ads1220_spi_cfg);
    adc_cs_low();
    (void)spi2_transfer_byte(ADS1220_CMD_RREG4, (uint8_t *)0);
    for (uint32_t i = 0u; i < 4u; ++i) {
        uint8_t b = 0u;
        (void)spi2_transfer_byte(0x00u, &b);
        out[i] = b;
    }
    (void)spi2_wait_idle();
    adc_cs_high();
}

void ads1220_start(void)
{
    (void)spi2_configure(&ads1220_spi_cfg);
    adc_cs_low();
    (void)spi2_transfer_byte(ADS1220_CMD_START, (uint8_t *)0);
    (void)spi2_wait_idle();
    adc_cs_high();
}

int ads1220_check_connection(uint8_t readback[4])
{
    uint8_t cfg[4];
    cfg[0] = ADS1220_CFG_REG0;
    cfg[1] = ADS1220_CFG_REG1;
    cfg[2] = ADS1220_CFG_REG2;
    cfg[3] = ADS1220_CFG_REG3;

    ads1220_reset();
    ads1220_write_regs(cfg);
    ads1220_read_regs(readback);

    int ok = (readback[0] == cfg[0])
          && (readback[1] == cfg[1])
          && (readback[2] == cfg[2])
          && (readback[3] == cfg[3]);

    if (ok) {
        ads1220_start();
    }
    return ok;
}

int ads1220_drdy_is_low(void)
{

    return ((GPIOC_IDR & PIN_ADC_DRDY) == 0u) ? 1 : 0;
}

int ads1220_read_sample(int32_t *sample)
{
    uint8_t bytes[3];
    if (spi2_configure(&ads1220_spi_cfg) != 0) { spi2_abort(); return -1; }
    adc_cs_low();
    int rc = spi2_transfer_byte(ADS1220_CMD_RDATA, (uint8_t *)0);
    for (uint32_t i = 0; i < 3u && rc == 0; ++i) {
        rc = spi2_transfer_byte(0u, &bytes[i]);
    }
    if (rc == 0) { rc = spi2_wait_idle(); }
    adc_cs_high();
    if (rc != 0) { spi2_abort(); return -1; }
    uint32_t raw = ((uint32_t)bytes[0] << 16) | ((uint32_t)bytes[1] << 8) | bytes[2];
    if (raw & 0x800000u) { raw |= 0xff000000u; }
    *sample = (int32_t)raw;
    return 0;
}

int32_t ads1220_read_raw(void)
{
    int32_t raw = 0;
    (void)ads1220_read_sample(&raw);
    return raw;
}
