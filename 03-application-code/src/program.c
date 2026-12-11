#include <stdint.h>

#include "ads1220.h"
#include "scale.h"
#include "sched.h"
#include "spi.h"
#include "st7789.h"
#include "timebase.h"
#include "ui.h"

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))
#define RCC_AHB1ENR  REG32(0x40023830u)
#define GPIOA_MODER  REG32(0x40020000u)
#define GPIOA_OTYPER REG32(0x40020004u)
#define GPIOA_BSRR   REG32(0x40020018u)

#define PIN_HEARTBEAT (1u << 6)

#define PRIO_ADC_ACQUIRE 0u
#define PRIO_SCALE_DSP   1u
#define PRIO_UI_RENDER   2u
#define PRIO_HEARTBEAT   3u

#define ADC_POLL_PERIOD_US     5000u
#define ADC_MIN_DRDY_GUARD_US  20000u
#define ADC_FALLBACK_PERIOD_US 55000u

static int      g_adc_ok;
static int32_t  g_latest_adc_raw;
static uint32_t g_last_adc_sample_us;
static uint32_t g_last_ui_max_us;
static uint8_t  g_drdy_prev_low;
static uint8_t  g_spi_tainted;
static uint8_t  g_ui_holdoff;
static uint8_t  g_hb_state;

static void heartbeat_gpio_init(void)
{
    RCC_AHB1ENR |= (1u << 0);
    (void)RCC_AHB1ENR;
    GPIOA_BSRR    = PIN_HEARTBEAT;
    GPIOA_OTYPER &= ~PIN_HEARTBEAT;
    GPIOA_MODER   = (GPIOA_MODER & ~(3u << 12)) | (1u << 12);
}

static void task_adc_acquire(uint32_t now_us, uint32_t fired_events)
{
    (void)fired_events;
    if (g_adc_ok == 0) {
        return;
    }

    uint32_t since_last = timebase_elapsed_us(g_last_adc_sample_us, now_us);
    int      drdy_low   = ads1220_drdy_is_low();

    int drdy_edge = (drdy_low != 0 && g_drdy_prev_low == 0 && since_last >= ADC_MIN_DRDY_GUARD_US);
    int timed_due = (since_last >= ADC_FALLBACK_PERIOD_US);
    g_drdy_prev_low = (uint8_t)drdy_low;

    if (!drdy_edge && !timed_due) {
        return;
    }

    g_last_adc_sample_us = now_us;
    int32_t sample       = ads1220_read_raw();

    if (g_spi_tainted != 0u) {
        g_spi_tainted = 0u;
        g_ui_holdoff  = 1u;
        return;
    }

    g_latest_adc_raw = sample;
    if (g_ui_holdoff != 0u) {
        g_ui_holdoff = 0u;
        if (ui_has_pending_work() != 0u) {
            sched_post_event(EVT_UI_DIRTY);
        }
    }
    sched_post_event(EVT_ADC_SAMPLE);
}

static void task_scale_engine(uint32_t now_us, uint32_t fired_events)
{
    (void)now_us;
    uint32_t ui_bits = 0u;

    if ((fired_events & EVT_TARE_REQ) != 0u) {
        scale_request_tare();
        ui_bits |= UI_DIRTY_STATUS | UI_DIRTY_COUNT | UI_DIRTY_WEIGHT;
    }

    if ((fired_events & EVT_ADC_SAMPLE) != 0u) {
        uint32_t chg = scale_process_sample(g_latest_adc_raw);
        if ((chg & SCALE_CHG_COUNT) != 0u)  { ui_bits |= UI_DIRTY_COUNT; }
        if ((chg & SCALE_CHG_WEIGHT) != 0u) { ui_bits |= UI_DIRTY_WEIGHT; }
        if ((chg & SCALE_CHG_RAW) != 0u)    { ui_bits |= UI_DIRTY_RAW; }
        if ((chg & SCALE_CHG_STATE) != 0u)  { ui_bits |= UI_DIRTY_STATUS; }
    }

    if (ui_bits != 0u) {
        ui_mark_dirty(ui_bits);
        sched_post_event(EVT_UI_DIRTY);
    }
}

static void task_ui_render(uint32_t now_us, uint32_t fired_events)
{
    (void)now_us;
    (void)fired_events;

    if (g_ui_holdoff != 0u || ui_has_pending_work() == 0u) {
        return;
    }

    uint32_t remaining = ui_render_one_slice();
    g_spi_tainted = 1u;
    if (remaining != 0u) {

        sched_post_event(EVT_UI_DIRTY);
    }
}

static void task_heartbeat(uint32_t now_us, uint32_t fired_events)
{
    (void)now_us;
    (void)fired_events;

    g_hb_state ^= 1u;
    if (g_hb_state != 0u) {
        GPIOA_BSRR = PIN_HEARTBEAT << 16;
        uint32_t cur_max = sched_get_max_cycle_us();
        if (cur_max != g_last_ui_max_us) {
            g_last_ui_max_us = cur_max;
            ui_mark_dirty(UI_DIRTY_TELEMETRY);
            sched_post_event(EVT_UI_DIRTY);
        }
    } else {
        GPIOA_BSRR = PIN_HEARTBEAT;
    }
}

void program(void)
{
    uint8_t adc_regs[4];
    for (uint32_t i = 0u; i < 4u; ++i) {
        adc_regs[i] = 0u;
    }

    heartbeat_gpio_init();

    spi2_init();
    ads1220_init();
    st7789_init();

    g_adc_ok = ads1220_check_connection(adc_regs);

    timebase_init();
    g_last_adc_sample_us = timebase_now_us();
    g_last_ui_max_us     = 0xFFFFFFFFu;
    g_drdy_prev_low      = (uint8_t)ads1220_drdy_is_low();
    g_spi_tainted        = 1u;
    g_ui_holdoff         = 0u;
    g_hb_state           = 0u;

    scale_init(g_adc_ok);
    ui_init(g_adc_ok, adc_regs);

    sched_init();
    (void)sched_register(PRIO_ADC_ACQUIRE, "adc_acq",   task_adc_acquire,  ADC_POLL_PERIOD_US, 500u,   EVT_NONE);
    (void)sched_register(PRIO_SCALE_DSP,   "scale_dsp", task_scale_engine, 0u,                 500u,   EVT_ADC_SAMPLE | EVT_TARE_REQ);
    (void)sched_register(PRIO_UI_RENDER,   "ui_render", task_ui_render,    0u,                 15000u, EVT_UI_DIRTY);
    (void)sched_register(PRIO_HEARTBEAT,   "heartbeat", task_heartbeat,    500000u,            500u,   EVT_NONE);

    sched_post_event(EVT_UI_DIRTY);
    sched_run_forever();
}
