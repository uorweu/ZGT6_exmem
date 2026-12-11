#include "scale.h"

#define DEFAULT_COUNTS_PER_GRAM    319
#define DEFAULT_STABLE_BAND_COUNTS 260
#define TARE_SAMPLE_COUNT          16u
#define MA_WINDOW_SIZE             8u
#define STABLE_CONFIRM_SAMPLES     3u
#define STEP_DETECT_COUNTS         180
#define STEP_CONFIRM_SAMPLES       2u
#define RAW_UI_HYST_COUNTS         25

#define AZT_MAX_SPAN_COUNTS        220
#define AZT_MAX_POS_COUNTS         70
#define AZT_MAX_NEG_COUNTS         (-300)
#define AZT_INTERVAL_SAMPLES       8u
#define ZERO_DEADBAND_MG           90

uint32_t target_count  = 30u;
uint32_t pills_counted = 0u;

static const pill_preset_t pill_presets[] = {
    {"PILL 1520MG", 1520u, 30u},
    {"STD 500MG",    500u, 30u},
    {"TAB 1000MG",  1000u, 20u},
};

#define PILL_PRESET_COUNT ((uint32_t)(sizeof(pill_presets) / sizeof(pill_presets[0])))

static scale_context_t ctx = {
    .counts_per_gram    = DEFAULT_COUNTS_PER_GRAM,
    .stable_band_counts = DEFAULT_STABLE_BAND_COUNTS,
    .active_preset_idx  = 0u,
    .zero_offset        = 0,
    .raw_latest         = 0,
    .filtered_counts    = 0,
    .net_counts         = 0,
    .window_span        = 0,
    .weight_mg          = 0,
    .sample_count       = 0u,
    .state              = SCALE_STATE_TARE,
};

static int32_t  med_buf[3];
static uint32_t med_idx;
static uint32_t med_fill;

static int32_t  ma_buf[MA_WINDOW_SIZE];
static uint32_t ma_idx;
static uint32_t ma_fill;

static int32_t  tare_sum;
static uint32_t tare_samples;
static uint32_t stable_streak;
static uint32_t step_streak;
static uint32_t azt_ticks;

static uint32_t      last_ui_pills;
static int32_t       last_ui_weight_dg;
static int32_t       last_ui_raw;
static scale_state_t last_ui_state;

static int32_t median3(int32_t a, int32_t b, int32_t c)
{
    if (a > b) { int32_t t = a; a = b; b = t; }
    if (b > c) { int32_t t = b; b = c; c = t; }
    if (a > b) { int32_t t = a; a = b; b = t; }
    return b;
}

static int32_t counts_to_mg(int32_t net_counts, int32_t counts_per_g)
{
    if (counts_per_g <= 0) {
        return 0;
    }

    int32_t whole_g = net_counts / counts_per_g;
    int32_t rem_c   = net_counts - (whole_g * counts_per_g);
    int32_t frac_mg = (rem_c * 1000) / counts_per_g;
    return (whole_g * 1000) + frac_mg;
}

void scale_init(int adc_ok)
{
    ctx.active_preset_idx = 0u;
    target_count          = pill_presets[0].target_pills;
    pills_counted         = 0u;

    ctx.zero_offset     = 0;
    ctx.raw_latest      = 0;
    ctx.filtered_counts = 0;
    ctx.net_counts      = 0;
    ctx.window_span     = 0;
    ctx.weight_mg       = 0;
    ctx.sample_count    = 0u;

    med_idx       = 0u;
    med_fill      = 0u;
    ma_idx        = 0u;
    ma_fill       = 0u;
    tare_sum      = 0;
    tare_samples  = 0u;
    stable_streak = 0u;
    step_streak   = 0u;
    azt_ticks     = 0u;

    ctx.state = adc_ok ? SCALE_STATE_TARE : SCALE_STATE_ADC_FAULT;

    last_ui_pills     = 0xFFFFFFFFu;
    last_ui_weight_dg = 0x7FFFFFFF;
    last_ui_raw       = 0x7FFFFFFF;
    last_ui_state     = (scale_state_t)0xFF;
}

void scale_request_tare(void)
{
    if (ctx.state == SCALE_STATE_ADC_FAULT) {
        return;
    }
    tare_sum      = 0;
    tare_samples  = 0u;
    stable_streak = 0u;
    step_streak   = 0u;
    azt_ticks     = 0u;
    ma_fill       = 0u;
    ma_idx        = 0u;
    ctx.state     = SCALE_STATE_TARE;
}

void scale_select_preset(uint32_t idx)
{
    if (idx >= PILL_PRESET_COUNT) {
        idx = 0u;
    }
    ctx.active_preset_idx = idx;
    target_count          = pill_presets[idx].target_pills;
}

const pill_preset_t *scale_get_preset(void)
{
    return &pill_presets[ctx.active_preset_idx];
}

const scale_context_t *scale_get_context(void)
{
    return &ctx;
}

uint32_t scale_process_sample(int32_t raw_sample)
{
    if (ctx.state == SCALE_STATE_ADC_FAULT) {
        return 0u;
    }

    ctx.raw_latest = raw_sample;
    ctx.sample_count++;

    med_buf[med_idx] = raw_sample;
    med_idx = (med_idx + 1u) % 3u;
    if (med_fill < 3u) {
        med_fill++;
    }
    int32_t med = (med_fill == 3u) ? median3(med_buf[0], med_buf[1], med_buf[2])
                                   : raw_sample;

    if (ctx.state == SCALE_STATE_TARE) {
        tare_sum += med;
        tare_samples++;
        if (tare_samples >= TARE_SAMPLE_COUNT) {
            ctx.zero_offset = tare_sum / (int32_t)TARE_SAMPLE_COUNT;
            ctx.state       = SCALE_STATE_READY;
        }
        ctx.filtered_counts = med;
        ctx.net_counts      = 0;
        ctx.weight_mg       = 0;
        pills_counted       = 0u;
    } else {

        if (ma_fill >= 4u) {
            int32_t delta = med - ctx.filtered_counts;
            if (delta < 0) {
                delta = -delta;
            }
            if (delta >= STEP_DETECT_COUNTS) {
                step_streak++;
                if (step_streak >= STEP_CONFIRM_SAMPLES) {
                    ma_fill       = 0u;
                    ma_idx        = 0u;
                    stable_streak = 0u;
                    step_streak   = 0u;
                }
            } else {
                step_streak = 0u;
            }
        }

        ma_buf[ma_idx] = med;
        ma_idx = (ma_idx + 1u) & (MA_WINDOW_SIZE - 1u);
        if (ma_fill < MA_WINDOW_SIZE) {
            ma_fill++;
        }

        int32_t sum  = 0;
        int32_t vmin = ma_buf[0];
        int32_t vmax = ma_buf[0];
        for (uint32_t i = 0u; i < ma_fill; ++i) {
            int32_t v = ma_buf[i];
            sum += v;
            if (v < vmin) { vmin = v; }
            if (v > vmax) { vmax = v; }
        }

        if (ma_fill == MA_WINDOW_SIZE) {
            ctx.filtered_counts = sum >> 3;
        } else {
            ctx.filtered_counts = sum / (int32_t)ma_fill;
        }

        ctx.window_span = vmax - vmin;
        ctx.net_counts  = ctx.filtered_counts - ctx.zero_offset;

        if (ma_fill == MA_WINDOW_SIZE && ctx.window_span <= AZT_MAX_SPAN_COUNTS
            && ctx.net_counts >= AZT_MAX_NEG_COUNTS && ctx.net_counts <= AZT_MAX_POS_COUNTS) {
            azt_ticks++;
            if (azt_ticks >= AZT_INTERVAL_SAMPLES) {
                azt_ticks = 0u;
                int32_t step = ctx.net_counts / 4;
                if (step == 0 && ctx.net_counts != 0) {
                    step = (ctx.net_counts > 0) ? 1 : -1;
                }
                ctx.zero_offset += step;
                ctx.net_counts   = ctx.filtered_counts - ctx.zero_offset;
            }
        } else {
            azt_ticks = 0u;
        }

        int32_t raw_mg = counts_to_mg(ctx.net_counts, ctx.counts_per_gram);
        if (raw_mg > -ZERO_DEADBAND_MG && raw_mg < ZERO_DEADBAND_MG) {
            ctx.weight_mg = 0;
        } else {
            ctx.weight_mg = raw_mg;
        }

        uint32_t pill_mg = pill_presets[ctx.active_preset_idx].pill_weight_mg;
        int32_t  half_mg = (int32_t)(pill_mg >> 1);
        int32_t  hyst_mg = (int32_t)(pill_mg / 6u);

        if (ctx.weight_mg <= (half_mg - hyst_mg)) {
            pills_counted = 0u;
        } else {
            int32_t cur_center_mg = (int32_t)pills_counted * (int32_t)pill_mg;
            int32_t diff_mg       = ctx.weight_mg - cur_center_mg;

            if (diff_mg > (half_mg + hyst_mg) || diff_mg < -(half_mg + hyst_mg)) {
                if (ctx.weight_mg <= half_mg) {
                    pills_counted = 0u;
                } else {
                    pills_counted = (uint32_t)((ctx.weight_mg + half_mg) / (int32_t)pill_mg);
                }
            }
        }

        if (ctx.window_span <= ctx.stable_band_counts && ma_fill == MA_WINDOW_SIZE) {
            if (stable_streak < STABLE_CONFIRM_SAMPLES) {
                stable_streak++;
            }
            if (stable_streak >= STABLE_CONFIRM_SAMPLES) {
                if (pills_counted >= target_count && target_count > 0u) {
                    ctx.state = SCALE_STATE_TARGET_REACHED;
                } else if (pills_counted > 0u) {
                    ctx.state = SCALE_STATE_STABLE;
                } else {
                    ctx.state = SCALE_STATE_READY;
                }
            }
        } else {
            stable_streak = 0u;
            ctx.state     = SCALE_STATE_SETTLING;
        }
    }

    uint32_t changed   = 0u;
    int32_t  weight_dg = ctx.weight_mg / 100;

    if (pills_counted != last_ui_pills) {
        last_ui_pills = pills_counted;
        changed |= SCALE_CHG_COUNT;
    }
    if (weight_dg != last_ui_weight_dg) {
        last_ui_weight_dg = weight_dg;
        changed |= SCALE_CHG_WEIGHT;
    }
    int32_t raw_diff = ctx.filtered_counts - last_ui_raw;
    if (raw_diff < 0) {
        raw_diff = -raw_diff;
    }
    if (last_ui_raw == 0x7FFFFFFF || raw_diff >= RAW_UI_HYST_COUNTS) {
        last_ui_raw = ctx.filtered_counts;
        changed |= SCALE_CHG_RAW;
    }
    if (ctx.state != last_ui_state) {
        last_ui_state = ctx.state;
        changed |= SCALE_CHG_STATE;
    }
    return changed;
}
