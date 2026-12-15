#include "ui.h"
#include "scale.h"
#include "sched.h"
#include "spi.h"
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
    uint8_t  row;
    uint8_t  retry;
    char     drawn[20];
    uint16_t drawn_fg[20];
    uint16_t drawn_bg[20];
    uint16_t drawn_x0;
    uint8_t  drawn_len;
} ui_job_t;

static const uint32_t field_bits[] = {
    UI_DIRTY_COUNT, UI_DIRTY_STATUS, UI_DIRTY_WEIGHT, UI_DIRTY_HEADER,
    UI_DIRTY_MEM, UI_DIRTY_RAW, UI_DIRTY_TELEMETRY
};
#define FIELD_COUNT (sizeof(field_bits) / sizeof(field_bits[0]))

static uint32_t ui_dirty_mask;
static uint32_t ui_active_mask;
static int      ui_adc_ok;
static uint8_t  ui_adc_regs[4];
static ui_job_t jobs[FIELD_COUNT];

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

static void ui_start_centered_job(ui_job_t *job, uint16_t y, const char *src, uint16_t fg, uint16_t bg, uint8_t scale)
{
    uint8_t len = 0u;
    while (src[len] != '\0' && len < (uint8_t)(sizeof(job->text) - 1u)) {
        job->text[len] = src[len];
        len++;
    }
    job->text[len] = '\0';

    if (len == 0u || scale == 0u) {
        job->len = 0u;
        return;
    }

    uint16_t char_w  = (uint16_t)(5u * scale);
    uint16_t gap_w   = (uint16_t)scale;
    uint16_t total_w = (uint16_t)(len * char_w + (len - 1u) * gap_w);
    job->x0        = (total_w < ST7789_WIDTH) ? (uint16_t)((ST7789_WIDTH - total_w) >> 1) : 0u;
    job->y         = y;
    job->fg        = fg;
    job->bg        = bg;
    job->scale     = scale;
    job->len       = len;
    job->idx       = 0u;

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

static void fmt_weight_line(int32_t cg, char out[13])
{
    out[0] = 'W';
    out[1] = 'T';
    out[2] = ':';

    uint32_t mag;
    if (cg < 0) {
        out[3] = '-';
        mag = (uint32_t)(-cg);
    } else {
        out[3] = '+';
        mag = (uint32_t)cg;
    }
    if (mag > 99999u) {
        mag = 99999u;
    }

    uint32_t whole = mag / 100u;
    uint32_t frac  = mag - (whole * 100u);
    fmt_u32_fixed(whole, 3u, &out[4]);
    out[7]  = '.';
    fmt_u32_fixed(frac, 2u, &out[8]);
    out[10] = ' ';
    out[11] = 'G';
    out[12] = '\0';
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

static void fmt_mem_line(char out[15])
{
    uintptr_t ram_addr   = (uintptr_t)&ui_dirty_mask;
    uintptr_t flash_addr = (uintptr_t)&ui_init;

    out[0]  = 'S';
    out[1]  = 'R';
    out[2]  = 'A';
    out[3]  = 'M';
    out[4]  = ':';
    out[5]  = (ram_addr >= 0x64000000u && ram_addr < 0x68000000u) ? 'E' : 'I';
    out[6]  = ' ';
    out[7]  = 'F';
    out[8]  = 'L';
    out[9]  = 'A';
    out[10] = 'S';
    out[11] = 'H';
    out[12] = ':';
    out[13] = (flash_addr >= 0x60000000u && flash_addr < 0x64000000u) ? 'E' : 'I';
    out[14] = '\0';
}

static void format_field(ui_job_t *job, uint32_t field)
{
    const scale_context_t *sc = scale_get_context();

    if (field == UI_DIRTY_COUNT) {
        char buf[8];
        fmt_count_line(pills_counted, target_count, buf);
        uint16_t fg = ST7789_BLACK;
        if (sc->state == SCALE_STATE_TARGET_REACHED) {
            fg = ST7789_GREEN;
        } else if (sc->state == SCALE_STATE_SETTLING) {
            fg = ST7789_BLUE;
        }
        ui_start_centered_job(job, 52u, buf, fg, ST7789_WHITE, 5u);
        return;
    }

    if (field == UI_DIRTY_STATUS) {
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
                label = sc->learned_notice ? "  LEARNED!  " : "  COUNTED   ";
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
        ui_start_centered_job(job, 178u, label, fg, ST7789_WHITE, 3u);
        return;
    }

    if (field == UI_DIRTY_WEIGHT) {
        char buf[13];
        fmt_weight_line(sc->display_cg, buf);
        ui_start_centered_job(job, 102u, buf, ST7789_BLACK, ST7789_WHITE, 3u);
        return;
    }

    if (field == UI_DIRTY_RAW) {
        char buf[13];
        fmt_raw_line(sc->filtered_counts, buf);
        ui_start_centered_job(job, 134u, buf, ST7789_BLUE, ST7789_WHITE, 2u);
        return;
    }

    if (field == UI_DIRTY_MEM) {
        char buf[15];
        fmt_mem_line(buf);
        ui_start_centered_job(job, 155u, buf, UI_NAVY, ST7789_WHITE, 2u);
        return;
    }

    if (field == UI_DIRTY_HEADER) {
        const pill_preset_t *preset = scale_get_preset();
        ui_start_centered_job(job, 12u, preset->name, ST7789_YELLOW, UI_NAVY, 2u);
        return;
    }

    if (field == UI_DIRTY_TELEMETRY) {
        char buf[19];
        fmt_telemetry_line(buf);
        ui_start_centered_job(job, 216u, buf, UI_GRAY, ST7789_WHITE, 2u);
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

    for (uint32_t i = 0u; i < FIELD_COUNT; ++i) {
        jobs[i].drawn_len = jobs[i].row = jobs[i].retry = 0u;
        for (uint32_t j = 0u; j < sizeof(jobs[i].drawn); ++j) {
            jobs[i].drawn[j] = 0;
        }
    }
    ui_active_mask = 0u;
    ui_dirty_mask = UI_DIRTY_ALL;
#ifndef ENABLE_LCD_DIAGNOSTICS
    ui_dirty_mask &= ~UI_DIRTY_RAW;
    if (adc_ok) { ui_dirty_mask &= ~UI_DIRTY_TELEMETRY; }
#endif
}

void ui_mark_dirty(uint32_t dirty_bits)
{
    ui_dirty_mask |= (dirty_bits & UI_DIRTY_ALL);
}

uint32_t ui_has_pending_work(void)
{
    return (ui_active_mask | ui_dirty_mask) != 0u;
}

static int render_field(ui_job_t *job, uint32_t bit)
{
    if ((ui_dirty_mask & bit) && job->row == 0u && !job->retry) {
        format_field(job, bit);
        ui_dirty_mask &= ~bit;
        ui_active_mask |= bit;
    }
    uint8_t erase = job->drawn_len && (job->drawn_x0 != job->x0 || job->drawn_len != job->len);
    uint8_t length = erase ? job->drawn_len : job->len;
    while (job->idx < length) {
        uint8_t i = job->idx;
        char c = erase ? ' ' : job->text[i];
        if (erase ? job->drawn[i] == 0 :
            (job->drawn[i] == c && job->drawn_bg[i] == job->bg &&
             (c == ' ' || job->drawn_fg[i] == job->fg))) {
            ++job->idx;
            continue;
        }
        uint16_t x = (erase ? job->drawn_x0 : job->x0) + i * 6u * job->scale;
        if (st7789_draw_glyph_row(x, job->y, c, job->fg, job->bg, job->scale, job->row) != 0) {
            job->retry = 1u;
            return -1;
        }
        job->retry = 0u;
        if (++job->row == 7u * job->scale) {
            job->row = 0u;
            job->drawn[i] = erase ? 0 : c;
            job->drawn_fg[i] = job->fg;
            job->drawn_bg[i] = job->bg;
            if (!erase) {
                job->drawn_len = length;
                job->drawn_x0 = job->x0;
            }
            ++job->idx;
        }
        return 0;
    }
    if (erase) {
        job->drawn_len = job->idx = 0u;
    } else {
        ui_active_mask &= ~bit;
    }
    return 0;
}

uint32_t ui_render_one_slice(void)
{
    uint32_t pending = ui_active_mask | ui_dirty_mask;
    uint32_t before = spi2_tx_sequence();
    uint32_t flags = 0u;
    for (uint32_t i = 0u; i < FIELD_COUNT; ++i) {
        if (pending & field_bits[i]) {
            if (render_field(&jobs[i], field_bits[i]) != 0) { flags |= UI_SLICE_FAILED; }
            break;
        }
    }
    if (spi2_tx_sequence() != before) { flags |= UI_SLICE_SENT; }
    if (ui_has_pending_work()) { flags |= UI_SLICE_PENDING; }
    return flags;
}
