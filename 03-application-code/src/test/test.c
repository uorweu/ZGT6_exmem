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
#define GPIOA_PUPDR  REG32(0x4002000Cu)
#define GPIOA_IDR    REG32(0x40020010u)
#define GPIOE_MODER  REG32(0x40021000u)
#define GPIOE_PUPDR  REG32(0x4002100Cu)
#define GPIOE_IDR    REG32(0x40021010u)

#define PIN_HEARTBEAT (1u << 6)

#define PRIO_ADC_ACQUIRE 0u
#define PRIO_SCALE_DSP   1u
#define PRIO_BUTTONS     2u
#define PRIO_UI_RENDER   3u
#define PRIO_HEARTBEAT   4u

#define ADC_POLL_PERIOD_US     5000u
#define ADC_MIN_DRDY_GUARD_US  20000u
#define ADC_FALLBACK_PERIOD_US 55000u
#define BUTTON_POLL_PERIOD_US  10000u
#define HEARTBEAT_PERIOD_US    500000u

static int      g_adc_ok;
static int32_t  g_latest_adc_raw;
static uint32_t g_last_adc_sample_us;
static uint8_t  g_drdy_prev_low;
static uint8_t  g_hb_state;
static uint32_t g_pending_flags;
static uint8_t  g_learn_pending;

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

static void step_adc_acquire(uint32_t now_us, uint32_t events)
{
    (void)events;
    if (g_adc_ok == 0) {
        return;
    }

    uint32_t since_last = timebase_elapsed_us(g_last_adc_sample_us, now_us);
    int      drdy_low   = ads1220_drdy_is_low();
    int      edge       = drdy_low && !g_drdy_prev_low && since_last >= ADC_MIN_DRDY_GUARD_US;
    g_drdy_prev_low     = (uint8_t)drdy_low;

    if (!edge && since_last < ADC_FALLBACK_PERIOD_US) {
        return;
    }

    g_last_adc_sample_us = now_us;
    int32_t sample = 0;
#ifdef ENABLE_SYSVIEW
    sysview_mark_start(SV_MARK_ADC_READ);
#endif
    int rc = ads1220_read_sample(&sample);
#ifdef ENABLE_SYSVIEW
    sysview_mark_stop(SV_MARK_ADC_READ);
#endif
    g_drdy_prev_low = (uint8_t)ads1220_drdy_is_low();
    if (rc == 0) {
        g_latest_adc_raw = sample;
        g_pending_flags |= EVT_ADC_SAMPLE;
    }
}

static void step_scale_dsp(uint32_t now_us, uint32_t events)
{
    static uint32_t learn_start_us;
    uint32_t ui_bits = 0u;

    if ((events & EVT_TARE_REQ) != 0u) {
        g_learn_pending = 0u;
        scale_request_tare();
        ui_bits |= UI_DIRTY_STATUS | UI_DIRTY_COUNT | UI_DIRTY_WEIGHT;
    }
    if ((events & EVT_PRESET_REQ) != 0u) {
        scale_select_preset(scale_get_context()->active_preset_idx + 1u);
        g_learn_pending = 0u;
        ui_bits |= UI_DIRTY_HEADER | UI_DIRTY_COUNT | UI_DIRTY_STATUS;
    }
    if ((events & (EVT_LEARN_REQ | EVT_TARE_REQ | EVT_PRESET_REQ)) == EVT_LEARN_REQ) {
        g_learn_pending = 1u;
        learn_start_us  = now_us;
    }
    if ((events & EVT_ADC_SAMPLE) != 0u) {
        uint32_t chg = scale_process_sample(g_latest_adc_raw);
        if ((chg & SCALE_CHG_COUNT) != 0u)  { ui_bits |= UI_DIRTY_COUNT; }
        if ((chg & SCALE_CHG_WEIGHT) != 0u) { ui_bits |= UI_DIRTY_WEIGHT; }
        if ((chg & SCALE_CHG_STATE) != 0u)  { ui_bits |= UI_DIRTY_STATUS | UI_DIRTY_COUNT; }
        if (g_learn_pending != 0u) {
            if (timebase_elapsed_us(learn_start_us, now_us) > 2000000u) {
                g_learn_pending = 0u;
            } else if (scale_learn_ten()) {
                ui_bits |= UI_DIRTY_COUNT | UI_DIRTY_STATUS;
                g_learn_pending = 0u;
            }
        }
    }

    if (ui_bits != 0u) {
        ui_mark_dirty(ui_bits);
    }
}

static void step_buttons(uint32_t now_us, uint32_t events)
{
    (void)events;
    static uint8_t  candidate;
    static uint8_t  debounced;
    static uint32_t changed_at[3];
    static const uint32_t actions[] = { EVT_TARE_REQ, EVT_PRESET_REQ, EVT_LEARN_REQ };

    uint32_t pe  = ~GPIOE_IDR;
    uint8_t  raw = ((pe >> 4) & 1u) | ((pe >> 2) & 2u) | ((GPIOA_IDR & 1u) << 2);
    if (raw == debounced && raw == candidate) {
        return;
    }
    for (uint32_t i = 0u; i < 3u; ++i) {
        uint8_t bit = (uint8_t)(1u << i);
        if ((raw ^ candidate) & bit) {
            candidate    ^= bit;
            changed_at[i] = now_us;
        } else if (((raw ^ debounced) & bit) && timebase_elapsed_us(changed_at[i], now_us) >= 20000u) {
            debounced ^= bit;
            if (raw & bit) {
                g_pending_flags |= actions[i];
            }
        }
    }
}

static void step_ui_render_full(uint32_t now_us, uint32_t events)
{
    (void)now_us;
    (void)events;

    while (ui_has_pending_work() != 0u) {
#ifdef ENABLE_SYSVIEW
        sysview_mark_start(SV_MARK_TFT_GLYPH);
#endif
        uint32_t res = ui_render_one_slice();
#ifdef ENABLE_SYSVIEW
        sysview_mark_stop(SV_MARK_TFT_GLYPH);
#endif
        if ((res & UI_SLICE_FAILED) != 0u) {
            break;
        }
    }
}

static void step_heartbeat(uint32_t now_us, uint32_t events)
{
    (void)now_us;
    (void)events;

    g_hb_state ^= 1u;
    if (g_hb_state != 0u) {
        GPIOA_BSRR = PIN_HEARTBEAT << 16;
    } else {
        GPIOA_BSRR = PIN_HEARTBEAT;
    }
}

void program(void)
{
    uint8_t adc_regs[4] = { 0u, 0u, 0u, 0u };

    heartbeat_gpio_init();
    buttons_init();
    spi2_init();
    ads1220_init();
    st7789_init();

    g_adc_ok = ads1220_check_connection(adc_regs);

    timebase_init();
    g_hb_state      = 0u;
    g_pending_flags = 0u;
    g_learn_pending = 0u;

    scale_init(g_adc_ok);
    ui_init(g_adc_ok, adc_regs);
    st7789_draw_text_centered(216u, "MODE: SUPERLOOP", ST7789_RED, ST7789_WHITE, 2u);

    g_last_adc_sample_us = timebase_now_us();
    g_drdy_prev_low      = (uint8_t)ads1220_drdy_is_low();

    sched_init();
    (void)sched_register(PRIO_ADC_ACQUIRE, "adc_acq",   step_adc_acquire,    ADC_POLL_PERIOD_US,    500u,  EVT_NONE);
    (void)sched_register(PRIO_SCALE_DSP,   "scale_dsp", step_scale_dsp,      0u,                    1000u, EVT_ADC_SAMPLE | EVT_TARE_REQ | EVT_PRESET_REQ | EVT_LEARN_REQ);
    (void)sched_register(PRIO_BUTTONS,     "buttons",   step_buttons,        BUTTON_POLL_PERIOD_US, 30u,   EVT_NONE);
    (void)sched_register(PRIO_UI_RENDER,   "ui_render", step_ui_render_full, 0u,                    5000u, EVT_UI_DIRTY);
    (void)sched_register(PRIO_HEARTBEAT,   "heartbeat", step_heartbeat,      HEARTBEAT_PERIOD_US,   500u,  EVT_NONE);

#ifdef ENABLE_SYSVIEW
    sysview_start();
#endif

    uint32_t last_adc_poll_us = timebase_now_us();
    uint32_t last_btn_poll_us = last_adc_poll_us;
    uint32_t last_hb_us       = last_adc_poll_us;

    for (;;) {
        uint8_t did_work = 0u;
        uint32_t now     = timebase_now_us();

        if (timebase_elapsed_us(last_adc_poll_us, now) >= ADC_POLL_PERIOD_US) {
            last_adc_poll_us = now;
#ifdef ENABLE_SYSVIEW
            sysview_task_start(PRIO_ADC_ACQUIRE);
#endif
            step_adc_acquire(now, EVT_NONE);
#ifdef ENABLE_SYSVIEW
            sysview_task_stop();
#endif
            did_work = 1u;
        }

        if (g_pending_flags != 0u) {
            uint32_t ev = g_pending_flags;
            g_pending_flags = 0u;
            now = timebase_now_us();
#ifdef ENABLE_SYSVIEW
            sysview_task_start(PRIO_SCALE_DSP);
#endif
            step_scale_dsp(now, ev);
#ifdef ENABLE_SYSVIEW
            sysview_task_stop();
#endif
            did_work = 1u;
        }

        now = timebase_now_us();
        if (timebase_elapsed_us(last_btn_poll_us, now) >= BUTTON_POLL_PERIOD_US) {
            last_btn_poll_us = now;
#ifdef ENABLE_SYSVIEW
            sysview_task_start(PRIO_BUTTONS);
#endif
            step_buttons(now, EVT_NONE);
#ifdef ENABLE_SYSVIEW
            sysview_task_stop();
#endif
            did_work = 1u;
        }

        if (ui_has_pending_work() != 0u) {
            now = timebase_now_us();
#ifdef ENABLE_SYSVIEW
            sysview_task_start(PRIO_UI_RENDER);
#endif
            step_ui_render_full(now, EVT_UI_DIRTY);
#ifdef ENABLE_SYSVIEW
            sysview_task_stop();
#endif
            did_work = 1u;
        }

        now = timebase_now_us();
        if (timebase_elapsed_us(last_hb_us, now) >= HEARTBEAT_PERIOD_US) {
            last_hb_us = now;
#ifdef ENABLE_SYSVIEW
            sysview_task_start(PRIO_HEARTBEAT);
#endif
            step_heartbeat(now, EVT_NONE);
#ifdef ENABLE_SYSVIEW
            sysview_task_stop();
#endif
            did_work = 1u;
        }

        if (did_work == 0u) {
#ifdef ENABLE_SYSVIEW
            sysview_enter_idle();
#endif
        }
    }
}
