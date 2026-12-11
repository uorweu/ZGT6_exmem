#include "ui.h"
#include "scale.h"
#include "sched.h"
#include "st7789.h"

#define UI_NAVY  0x0010u
#define UI_GRAY  0x7BEFu
#define UI_AMBER 0xFD20u

typedef struct {
    char     text[20];
    uint16_t x0;
    uint16_t y;
    uint16_t fg;
    uint16_t bg;
    uint8_t  scale;
    uint8_t  len;
    uint8_t  idx;
    uint8_t  active;
} ui_job_t;

static uint32_t ui_dirty_mask;
static int      ui_adc_ok;
static uint8_t  ui_adc_regs[4];
static ui_job_t ui_job;

static const char hex_digits[16] = {
    '0', '1', '2', '3', '4', '5', '6', '7',
    '8', '9', 'A', 'B', 'C', 'D', 'E', 'F'
};

static void fmt_u32_fixed(uint32_t val, uint32_t digits, char *out)
{
    static const uint32_t pow10[7] = {
        1u, 10u, 100u, 1000u, 10000u, 100000u, 1000000u
    };
    if (digits == 0u || digits > 7u) {
        return;
    }
    uint32_t maxv = pow10[digits - 1u] * 10u - 1u;
    if (val > maxv) {
        val = maxv;
    }
    for (uint32_t i = 0u; i < digits; ++i) {
        uint32_t p = pow10[digits - 1u - i];
        uint8_t  d = 0u;
        while (val >= p) {
            val -= p;
            d++;
        }
        out[i] = (char)('0' + d);
    }
}

static void ui_start_centered_job(uint16_t y, const char *src, uint16_t fg, uint16_t bg, uint8_t scale)
{
    uint8_t len = 0u;
    while (src[len] != '\0' && len < (uint8_t)(sizeof(ui_job.text) - 1u)) {
        ui_job.text[len] = src[len];
        len++;
    }
    ui_job.text[len] = '\0';

    if (len == 0u || scale == 0u) {
        ui_job.active = 0u;
        return;
    }

    uint16_t char_w  = (uint16_t)(5u * scale);
    uint16_t gap_w   = (uint16_t)scale;
    uint16_t total_w = (uint16_t)(len * char_w + (len - 1u) * gap_w);
    ui_job.x0        = (total_w < ST7789_WIDTH) ? (uint16_t)((ST7789_WIDTH - total_w) >> 1) : 0u;
    ui_job.y         = y;
    ui_job.fg        = fg;
    ui_job.bg        = bg;
    ui_job.scale     = scale;
    ui_job.len       = len;
    ui_job.idx       = 0u;
    ui_job.active    = 1u;
}

static void fmt_count_line(uint32_t pills, uint32_t target, char out[8])
{
    fmt_u32_fixed(pills, 2u, &out[0]);
    out[2] = ' ';
    out[3] = '/';
    out[4] = ' ';
    fmt_u32_fixed(target, 2u, &out[5]);
    out[7] = '\0';
}

static void fmt_weight_line(int32_t weight_mg, char out[12])
{
    out[0] = 'W';
    out[1] = 'T';
    out[2] = ':';

    int32_t dg = weight_mg / 100;
    uint32_t mag;
    if (dg < 0) {
        out[3] = '-';
        mag = (uint32_t)(-dg);
    } else {
        out[3] = '+';
        mag = (uint32_t)dg;
    }
    if (mag > 9999u) {
        mag = 9999u;
    }

    uint32_t whole = mag / 10u;
    uint32_t frac  = mag - (whole * 10u);
    fmt_u32_fixed(whole, 3u, &out[4]);
    out[7]  = '.';
    out[8]  = (char)('0' + frac);
    out[9]  = ' ';
    out[10] = 'G';
    out[11] = '\0';
}

static void fmt_raw_line(int32_t val, char out[13])
{
    out[0] = 'R';
    out[1] = 'A';
    out[2] = 'W';
    out[3] = ':';

    uint32_t mag;
    if (val < 0) {
        out[4] = '-';
        mag = (uint32_t)(-(val + 1)) + 1u;
    } else {
        out[4] = '+';
        mag = (uint32_t)val;
    }
    if (mag > 9999999u) {
        mag = 9999999u;
    }
    fmt_u32_fixed(mag, 7u, &out[5]);
    out[12] = '\0';
}

static void fmt_telemetry_line(char out[19])
{

    out[0] = 'A';
    out[1] = 'D';
    out[2] = 'C';
    out[3] = ':';
    if (ui_adc_ok) {
        uint32_t max_us = sched_get_max_cycle_us();
        out[4]  = 'O';
        out[5]  = 'K';
        out[6]  = ' ';
        out[7]  = 'M';
        out[8]  = 'A';
        out[9]  = 'X';
        out[10] = ':';
        fmt_u32_fixed(max_us, 5u, &out[11]);
        out[16] = 'U';
        out[17] = 'S';
        out[18] = '\0';
    } else {
        out[4]  = 'N';
        out[5]  = 'O';
        out[6]  = ' ';
        out[7]  = hex_digits[(ui_adc_regs[0] >> 4) & 0xFu];
        out[8]  = hex_digits[ui_adc_regs[0] & 0xFu];
        out[9]  = ' ';
        out[10] = hex_digits[(ui_adc_regs[1] >> 4) & 0xFu];
        out[11] = hex_digits[ui_adc_regs[1] & 0xFu];
        out[12] = ' ';
        out[13] = hex_digits[(ui_adc_regs[2] >> 4) & 0xFu];
        out[14] = hex_digits[ui_adc_regs[2] & 0xFu];
        out[15] = ' ';
        out[16] = hex_digits[(ui_adc_regs[3] >> 4) & 0xFu];
        out[17] = hex_digits[ui_adc_regs[3] & 0xFu];
        out[18] = '\0';
    }
}

static void ui_pick_next_job(void)
{
    const scale_context_t *sc = scale_get_context();

    if ((ui_dirty_mask & UI_DIRTY_COUNT) != 0u) {
        ui_dirty_mask &= ~UI_DIRTY_COUNT;
        char buf[8];
        fmt_count_line(pills_counted, target_count, buf);
        uint16_t fg = ST7789_BLACK;
        if (sc->state == SCALE_STATE_TARGET_REACHED) {
            fg = ST7789_GREEN;
        } else if (sc->state == SCALE_STATE_SETTLING) {
            fg = ST7789_BLUE;
        }
        ui_start_centered_job(52u, buf, fg, ST7789_WHITE, 5u);
        return;
    }

    if ((ui_dirty_mask & UI_DIRTY_STATUS) != 0u) {
        ui_dirty_mask &= ~UI_DIRTY_STATUS;
        const char *label = "   READY    ";
        uint16_t    fg    = ST7789_GREEN;
        switch (sc->state) {
            case SCALE_STATE_TARE:
                label = "  TARE...   ";
                fg    = UI_AMBER;
                break;
            case SCALE_STATE_READY:
                label = "   READY    ";
                fg    = ST7789_GREEN;
                break;
            case SCALE_STATE_SETTLING:
                label = "  SETTLING  ";
                fg    = ST7789_BLUE;
                break;
            case SCALE_STATE_STABLE:
                label = "  COUNTED   ";
                fg    = ST7789_BLACK;
                break;
            case SCALE_STATE_TARGET_REACHED:
                label = "TARGET DONE!";
                fg    = ST7789_GREEN;
                break;
            default:
                label = " ADC ERROR  ";
                fg    = ST7789_RED;
                break;
        }
        ui_start_centered_job(178u, label, fg, ST7789_WHITE, 3u);
        return;
    }

    if ((ui_dirty_mask & UI_DIRTY_WEIGHT) != 0u) {
        ui_dirty_mask &= ~UI_DIRTY_WEIGHT;
        char buf[12];
        fmt_weight_line(sc->weight_mg, buf);
        ui_start_centered_job(106u, buf, ST7789_BLACK, ST7789_WHITE, 3u);
        return;
    }

    if ((ui_dirty_mask & UI_DIRTY_RAW) != 0u) {
        ui_dirty_mask &= ~UI_DIRTY_RAW;
        char buf[13];
        fmt_raw_line(sc->filtered_counts, buf);
        ui_start_centered_job(144u, buf, ST7789_BLUE, ST7789_WHITE, 2u);
        return;
    }

    if ((ui_dirty_mask & UI_DIRTY_HEADER) != 0u) {
        ui_dirty_mask &= ~UI_DIRTY_HEADER;
        const pill_preset_t *preset = scale_get_preset();
        ui_start_centered_job(12u, preset->name, ST7789_YELLOW, UI_NAVY, 2u);
        return;
    }

    if ((ui_dirty_mask & UI_DIRTY_TELEMETRY) != 0u) {
        ui_dirty_mask &= ~UI_DIRTY_TELEMETRY;
        char buf[19];
        fmt_telemetry_line(buf);
        ui_start_centered_job(216u, buf, UI_GRAY, ST7789_WHITE, 2u);
        return;
    }
}

void ui_init(int adc_ok, const uint8_t adc_regs[4])
{
    ui_adc_ok = adc_ok;
    for (uint32_t i = 0u; i < 4u; ++i) {
        ui_adc_regs[i] = (adc_regs != (const uint8_t *)0) ? adc_regs[i] : 0u;
    }

    st7789_clear(ST7789_WHITE);
    st7789_fill_rect(0u, 0u, ST7789_WIDTH, 38u, UI_NAVY);
    st7789_fill_rect(0u, 208u, ST7789_WIDTH, 2u, UI_GRAY);

    ui_job.active = 0u;
    ui_dirty_mask = UI_DIRTY_ALL;
}

void ui_mark_dirty(uint32_t dirty_bits)
{
    ui_dirty_mask |= (dirty_bits & UI_DIRTY_ALL);
}

uint32_t ui_has_pending_work(void)
{
    return (ui_job.active != 0u || ui_dirty_mask != 0u) ? 1u : 0u;
}

uint32_t ui_render_one_slice(void)
{
    if (ui_job.active == 0u) {
        ui_pick_next_job();
    }

    if (ui_job.active != 0u) {
        uint16_t step = (uint16_t)(6u * ui_job.scale);
        uint16_t cx   = (uint16_t)(ui_job.x0 + (uint16_t)ui_job.idx * step);
        st7789_draw_char_scaled(cx, ui_job.y, ui_job.text[ui_job.idx],
                                ui_job.fg, ui_job.bg, ui_job.scale);
        ui_job.idx++;
        if (ui_job.idx >= ui_job.len) {
            ui_job.active = 0u;
        }
    }

    return (ui_job.active != 0u) ? (ui_dirty_mask | 0x80000000u) : ui_dirty_mask;
}
