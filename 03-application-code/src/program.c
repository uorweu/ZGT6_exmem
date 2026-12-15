#include <stdint.h>

#include "ads1220.h"
#include "scale.h"
#include "sched.h"
#include "spi.h"
#include "st7789.h"
#include "timebase.h"
#include "ui.h"
#ifdef ENABLE_SYSVIEW
#include "sysview_port.h"
#endif

#define REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))
#define RCC_AHB1ENR  REG32(0x40023830u)
#define GPIOA_MODER  REG32(0x40020000u)
#define GPIOA_OTYPER REG32(0x40020004u)
#define GPIOA_BSRR   REG32(0x40020018u)

#define GPIOA_PUPDR REG32(0x4002000Cu)
#define GPIOA_IDR   REG32(0x40020010u)
#define GPIOE_MODER REG32(0x40021000u)
#define GPIOE_PUPDR REG32(0x4002100Cu)
#define GPIOE_IDR   REG32(0x40021010u)

#define PIN_HEARTBEAT (1u << 6)

#define PRIO_ADC_ACQUIRE 0u
#define PRIO_SCALE_DSP   1u
#define PRIO_BUTTONS     2u
#define PRIO_UI_RENDER   3u
#define PRIO_HEARTBEAT   4u

#define ADC_POLL_PERIOD_US     5000u
#define ADC_MIN_DRDY_GUARD_US  20000u
#define ADC_FALLBACK_PERIOD_US 55000u
#define TFT_BURST_LIMIT_US     35000u

static int      g_adc_ok;
static int32_t  g_latest_adc_raw;
static uint32_t g_last_adc_sample_us;
#ifdef ENABLE_LCD_DIAGNOSTICS
static uint32_t g_last_ui_max_us;
#endif
static uint8_t g_ui_retry;
static uint8_t g_boundary_uncertain;
static uint8_t g_learn_pending;
static volatile struct {
    uint32_t edge_reads;
    uint32_t watchdogs;
    uint32_t taint_discards;
    uint32_t accepted;
    uint32_t read_errors;
} adc_diag;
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

static void buttons_init(void)
{
    RCC_AHB1ENR |= (1u << 4) | 1u;
    (void)RCC_AHB1ENR;
    GPIOE_PUPDR = (GPIOE_PUPDR & ~(15u << 6)) | (5u << 6);
    GPIOE_MODER &= ~(15u << 6);
    GPIOA_PUPDR = (GPIOA_PUPDR & ~3u) | 2u;
    GPIOA_MODER &= ~3u;
}

static void task_buttons(uint32_t now_us, uint32_t events)
{
    (void)events;
    static uint8_t candidate, debounced;
    static uint32_t changed_at[3];
    static const uint32_t actions[] = { EVT_TARE_REQ, EVT_PRESET_REQ, EVT_LEARN_REQ };
    uint32_t pe = ~GPIOE_IDR;
    uint8_t raw = ((pe >> 4) & 1u) | ((pe >> 2) & 2u) | ((GPIOA_IDR & 1u) << 2);
    if (raw == debounced && raw == candidate) { return; }
    for (uint32_t i = 0u; i < 3u; ++i) {
        uint8_t bit = 1u << i;
        if ((raw ^ candidate) & bit) {
            candidate ^= bit;
            changed_at[i] = now_us;
        } else if (((raw ^ debounced) & bit) && now_us - changed_at[i] >= 20000u) {
            debounced ^= bit;
            if (raw & bit) { sched_post_event(actions[i]); }
        }
    }
}

static void park_ui(void)
{
#ifdef ENABLE_SYSVIEW
    if (!g_ui_holdoff) { sysview_mark_start(SV_MARK_QUIET_WIN); }
#endif
    g_ui_holdoff = 1u;
}

static void task_adc_acquire(uint32_t now_us, uint32_t fired_events)
{
    (void)fired_events;
    if (g_adc_ok == 0) {
        return;
    }

    uint32_t since_last = timebase_elapsed_us(g_last_adc_sample_us, now_us);
    int      drdy_low   = ads1220_drdy_is_low();

    int edge = drdy_low && !g_drdy_prev_low && since_last >= ADC_MIN_DRDY_GUARD_US;
    g_drdy_prev_low = (uint8_t)drdy_low;
    if (!edge && since_last < ADC_FALLBACK_PERIOD_US) { return; }
    g_last_adc_sample_us = now_us;
    int32_t sample;
#ifdef ENABLE_SYSVIEW
    sysview_mark_start(SV_MARK_ADC_READ);
#endif
    int rc = ads1220_read_sample(&sample);
#ifdef ENABLE_SYSVIEW
    sysview_mark_stop(SV_MARK_ADC_READ);
#endif
    g_drdy_prev_low = (uint8_t)ads1220_drdy_is_low();
    if (edge) { ++adc_diag.edge_reads; }
    else { ++adc_diag.watchdogs; }
    if (rc != 0) { ++adc_diag.read_errors; }
    int uncertain = !edge || rc != 0 || g_drdy_prev_low;
    if (uncertain || g_spi_tainted) {
        if (edge && rc == 0 && g_spi_tainted) { ++adc_diag.taint_discards; }
        g_spi_tainted = uncertain || g_boundary_uncertain;
        g_boundary_uncertain = 0u;
        if (uncertain) { g_learn_pending = 0u; }
        park_ui();
        return;
    }

    ++adc_diag.accepted;
    g_latest_adc_raw = sample;
    if (g_ui_holdoff != 0u) {
        g_ui_holdoff = 0u;
#ifdef ENABLE_SYSVIEW
        sysview_mark_stop(SV_MARK_QUIET_WIN);
#endif
        if (ui_has_pending_work() != 0u) {
            sched_post_event(EVT_UI_DIRTY);
        }
    }
    sched_post_event(EVT_ADC_SAMPLE);
}

static void task_scale_engine(uint32_t now_us, uint32_t fired_events)
{
    static uint32_t learn_start_us;
    uint32_t ui_bits = 0u;

    if ((fired_events & EVT_TARE_REQ) != 0u) {
        g_learn_pending = 0u;
        scale_request_tare();
        ui_bits |= UI_DIRTY_STATUS | UI_DIRTY_COUNT | UI_DIRTY_WEIGHT;
    }

    if (fired_events & EVT_PRESET_REQ) {
        scale_select_preset(scale_get_context()->active_preset_idx + 1u);
        g_learn_pending = 0u;
        ui_bits |= UI_DIRTY_HEADER | UI_DIRTY_COUNT | UI_DIRTY_STATUS;
    }
    if ((fired_events & (EVT_LEARN_REQ | EVT_TARE_REQ | EVT_PRESET_REQ)) == EVT_LEARN_REQ) {
        g_learn_pending = 1u;
        learn_start_us = now_us;
    }

    if ((fired_events & EVT_ADC_SAMPLE) != 0u) {
        uint32_t chg = scale_process_sample(g_latest_adc_raw);
        if ((chg & SCALE_CHG_COUNT) != 0u)  { ui_bits |= UI_DIRTY_COUNT; }
        if ((chg & SCALE_CHG_WEIGHT) != 0u) { ui_bits |= UI_DIRTY_WEIGHT; }
        if (g_learn_pending) {
            if (now_us - learn_start_us > 2000000u) {
                g_learn_pending = 0u;
            } else if (scale_learn_ten()) {
                ui_bits |= UI_DIRTY_COUNT | UI_DIRTY_STATUS;
                g_learn_pending = 0u;
            }
        }
#ifdef ENABLE_LCD_DIAGNOSTICS
        if ((chg & SCALE_CHG_RAW) != 0u)    { ui_bits |= UI_DIRTY_RAW; }
#endif
        if ((chg & SCALE_CHG_STATE) != 0u)  { ui_bits |= UI_DIRTY_STATUS | UI_DIRTY_COUNT; }
    }

    if (ui_bits != 0u) {
        ui_mark_dirty(ui_bits);
        sched_post_event(EVT_UI_DIRTY);
    }
}

static void task_ui_render(uint32_t now_us, uint32_t fired_events)
{
    (void)fired_events;

    if (g_ui_retry || g_ui_holdoff != 0u || ui_has_pending_work() == 0u) {
        return;
    }

    if (g_adc_ok && g_spi_tainted && now_us - g_last_adc_sample_us >= TFT_BURST_LIMIT_US) {
        park_ui();
        return;
    }

#ifdef ENABLE_SYSVIEW
    sysview_mark_start(SV_MARK_TFT_GLYPH);
#endif
    uint32_t result = ui_render_one_slice();
#ifdef ENABLE_SYSVIEW
    sysview_mark_stop(SV_MARK_TFT_GLYPH);
#endif
    if (g_adc_ok && (result & UI_SLICE_SENT)) {
        g_spi_tainted = 1u;
        g_boundary_uncertain = (uint8_t)ads1220_drdy_is_low();
        if (g_boundary_uncertain) {
            park_ui();
        }
    }
    if (result & UI_SLICE_FAILED) { g_ui_retry = 1u; }
    else if (result & UI_SLICE_PENDING) { sched_post_event(EVT_UI_DIRTY); }
}

static void task_heartbeat(uint32_t now_us, uint32_t fired_events)
{
    (void)now_us;
    (void)fired_events;

    if (g_ui_retry) {
        g_ui_retry = 0u;
        sched_post_event(EVT_UI_DIRTY);
    }
    g_hb_state ^= 1u;
    if (g_hb_state != 0u) {
        GPIOA_BSRR = PIN_HEARTBEAT << 16;
#ifdef ENABLE_LCD_DIAGNOSTICS
        uint32_t cur_max = sched_get_max_cycle_us();
        if (cur_max != g_last_ui_max_us) {
            g_last_ui_max_us = cur_max;
            ui_mark_dirty(UI_DIRTY_TELEMETRY);
            sched_post_event(EVT_UI_DIRTY);
        }
#endif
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
    buttons_init();

    spi2_init();
    ads1220_init();
    st7789_init();

    g_adc_ok = ads1220_check_connection(adc_regs);

    timebase_init();
#ifdef ENABLE_LCD_DIAGNOSTICS
    g_last_ui_max_us = 0xFFFFFFFFu;
#endif
    g_spi_tainted        = 1u;
    g_ui_holdoff         = 0u;
    g_hb_state           = 0u;

    scale_init(g_adc_ok);
    ui_init(g_adc_ok, adc_regs);
    g_last_adc_sample_us = timebase_now_us();
    g_drdy_prev_low = (uint8_t)ads1220_drdy_is_low();
    g_boundary_uncertain = g_drdy_prev_low;

    sched_init();
    (void)sched_register(PRIO_ADC_ACQUIRE, "adc_acq",   task_adc_acquire,  ADC_POLL_PERIOD_US, 500u,   EVT_NONE);
    (void)sched_register(PRIO_SCALE_DSP,   "scale_dsp", task_scale_engine, 0u,                 1000u,  EVT_ADC_SAMPLE | EVT_TARE_REQ | EVT_PRESET_REQ | EVT_LEARN_REQ);
    (void)sched_register(PRIO_BUTTONS,     "buttons",   task_buttons,      10000u,             30u,    EVT_NONE);
    (void)sched_register(PRIO_UI_RENDER,   "ui_render", task_ui_render,    0u,                 5000u,  EVT_UI_DIRTY);
    (void)sched_register(PRIO_HEARTBEAT,   "heartbeat", task_heartbeat,    500000u,            500u,   EVT_NONE);

#ifdef ENABLE_SYSVIEW
    sysview_start();
#endif

    sched_post_event(EVT_UI_DIRTY);
    sched_run_forever();
}
