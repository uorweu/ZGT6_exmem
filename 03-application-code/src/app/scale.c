#include "scale.h"

#define COUNTS_PER_100G       33380
#define STABLE_BAND_COUNTS    190
#define STEP_COUNTS           130
#define ZERO_TRACK_POS_COUNTS 24
#define ZERO_TRACK_NEG_COUNTS (-500)
#define TARE_SAMPLES          16u
#define WINDOW_SIZE           8u

_Static_assert(COUNTS_PER_100G >= 2000 && COUNTS_PER_100G <= 1000000, "scale slope out of range");

uint32_t target_count  = 30u;
uint32_t pills_counted = 0u;

static const pill_preset_t pill_presets[] = {
    {"PILL 1531MG", 1531u, 30u},
    {"STD 500MG",    500u, 30u},
    {"TAB 1000MG",  1000u, 20u},
};

#define PILL_PRESET_COUNT ((uint32_t)(sizeof(pill_presets) / sizeof(pill_presets[0])))

static scale_context_t ctx;
static uint32_t learned_q8[PILL_PRESET_COUNT];
static int32_t med_buf[3];
static uint8_t med_idx;
static uint8_t med_fill;
static int32_t window[WINDOW_SIZE];
static uint8_t window_idx;
static uint8_t window_fill;
static int32_t filter_q4;
static int32_t filter_remainder;
static int32_t tare_sum;
static int32_t tare_min;
static int32_t tare_max;
static uint8_t tare_samples;
static int8_t step_direction;
static uint8_t stable_samples;
static uint8_t zero_ticks;
static int32_t last_raw;

static int32_t median3(int32_t a, int32_t b, int32_t c)
{
    if (a > b) { int32_t t = a; a = b; b = t; }
    if (b > c) { int32_t t = b; b = c; c = t; }
    if (a > b) { int32_t t = a; a = b; b = t; }
    return b;
}

static int32_t counts_to_mg(int32_t counts)
{
    uint32_t c = counts < 0 ? (uint32_t)-counts : (uint32_t)counts;
    uint32_t divisor = (uint32_t)ctx.counts_per_100g;
    uint32_t whole = c / divisor;
    uint32_t scaled = (c % divisor) * 1000u;
    uint32_t mg = whole * 100000u + (scaled / divisor) * 100u
                + ((scaled % divisor) * 100u + divisor / 2u) / divisor;
    return counts < 0 ? -(int32_t)mg : (int32_t)mg;
}

static uint32_t nominal_q8(uint32_t idx)
{
    uint32_t product = pill_presets[idx].pill_weight_mg * (uint32_t)ctx.counts_per_100g;
    return (product / 100000u) * 256u + ((product % 100000u) * 256u + 50000u) / 100000u;
}

static void update_count(void)
{
    uint32_t q = ctx.counts_per_pill_q8;
    uint32_t net = ctx.net_counts > 0 ? (uint32_t)ctx.net_counts * 256u : 0u;
    uint32_t whole = net / q;
    uint32_t rem = net % q;
    uint32_t next = whole + (rem >= (q + 1u) / 2u);
    if (next > pills_counted && whole == pills_counted && rem < q / 2u + q / 8u) {
        return;
    }
    if (next < pills_counted && whole + 1u == pills_counted && rem > q / 2u - q / 8u) {
        return;
    }
    pills_counted = next;
}

void scale_select_preset(uint32_t idx)
{
    if (idx >= PILL_PRESET_COUNT) {
        idx = 0u;
    }
    ctx.active_preset_idx = idx;
    ctx.counts_per_pill_q8 = learned_q8[idx] ? learned_q8[idx] : nominal_q8(idx);
    ctx.learned_notice = 0u;
    target_count = pill_presets[idx].target_pills;
    pills_counted = 0u;
    update_count();
    if (ctx.state == SCALE_STATE_STABLE || ctx.state == SCALE_STATE_TARGET_REACHED) {
        if (pills_counted >= target_count) { ctx.state = SCALE_STATE_TARGET_REACHED; }
        else { ctx.state = pills_counted ? SCALE_STATE_STABLE : SCALE_STATE_READY; }
    }
}

int scale_learn_ten(void)
{
    if (stable_samples < WINDOW_SIZE || step_direction || ctx.net_counts <= 0 ||
        (ctx.state != SCALE_STATE_STABLE && ctx.state != SCALE_STATE_TARGET_REACHED)) {
        return 0;
    }
    int32_t sum = 0;
    for (uint32_t i = 0; i < WINDOW_SIZE; ++i) {
        sum += window[i] - ctx.zero_offset;
    }
    if (sum <= 0) { return 0; }
    uint32_t mean_q8 = (uint32_t)sum * (256u / WINDOW_SIZE);
    uint32_t value = mean_q8 / 10u + ((mean_q8 % 10u) >= 5u);
    uint32_t nominal = nominal_q8(ctx.active_preset_idx);
    if (value < nominal / 2u || value > nominal + nominal / 2u) {
        return 0;
    }
    learned_q8[ctx.active_preset_idx] = value;
    ctx.counts_per_pill_q8 = value;
    update_count();
    ctx.state = SCALE_STATE_STABLE;
    ctx.learned_notice = 1u;
    return 1;
}

void scale_request_tare(void)
{
    if (ctx.state == SCALE_STATE_ADC_FAULT) {
        return;
    }
    tare_samples = 0u;
    tare_sum = 0;
    med_fill = med_idx = window_fill = window_idx = 0u;
    stable_samples = zero_ticks = 0u;
    step_direction = 0;
    filter_remainder = 0;
    ctx.net_counts = ctx.display_cg = ctx.weight_mg = 0;
    ctx.learned_notice = 0u;
    pills_counted = 0u;
    ctx.state = SCALE_STATE_TARE;
}

void scale_init(int adc_ok)
{
    for (uint32_t i = 0; i < PILL_PRESET_COUNT; ++i) {
        learned_q8[i] = 0u;
    }
    ctx.sample_count = 0u;
    ctx.raw_latest = ctx.filtered_counts = ctx.net_counts = ctx.zero_offset = 0;
    ctx.window_span = ctx.display_cg = ctx.weight_mg = last_raw = 0;
    ctx.counts_per_100g = COUNTS_PER_100G;
    ctx.counts_per_gram = (COUNTS_PER_100G + 50) / 100;
    ctx.stable_band_counts = STABLE_BAND_COUNTS;
    ctx.state = adc_ok ? SCALE_STATE_TARE : SCALE_STATE_ADC_FAULT;
    scale_select_preset(0u);
    scale_request_tare();
}

const pill_preset_t *scale_get_preset(void)
{
    return &pill_presets[ctx.active_preset_idx];
}

const scale_context_t *scale_get_context(void)
{
    return &ctx;
}

static void tare_sample(int32_t med)
{
    if (tare_samples == 0u) {
        tare_min = tare_max = med;
    }
    if (med < tare_min) { tare_min = med; }
    if (med > tare_max) { tare_max = med; }
    if (tare_max - tare_min > ctx.stable_band_counts) {
        tare_samples = 0u;
        tare_sum = 0;
        tare_min = tare_max = med;
    }
    ctx.filtered_counts = med;
    tare_sum += med;
    if (++tare_samples == TARE_SAMPLES) {
        ctx.zero_offset = tare_sum / (int32_t)TARE_SAMPLES;
        filter_q4 = ctx.zero_offset * 16;
        ctx.state = SCALE_STATE_READY;
    }
}

static void filter_sample(int32_t med)
{
    int32_t error = med * 16 - filter_q4;
    int8_t direction = error > STEP_COUNTS * 16 ? 1 : error < -STEP_COUNTS * 16 ? -1 : 0;
    if (direction && direction == step_direction) {
        filter_q4 = med * 16;
        filter_remainder = 0;
        stable_samples = 0u;
        window_fill = window_idx = 0u;
    } else {
        int32_t correction = error + filter_remainder;
        filter_q4 += correction / 16;
        filter_remainder = correction % 16;
    }
    step_direction = direction;
    ctx.filtered_counts = (filter_q4 + (filter_q4 >= 0 ? 8 : -8)) / 16;
    window[window_idx] = med;
    window_idx = (window_idx + 1u) % WINDOW_SIZE;
    if (window_fill < WINDOW_SIZE) { ++window_fill; }
    int32_t lo = window[0], hi = lo;
    for (uint32_t i = 1; i < window_fill; ++i) {
        if (window[i] < lo) { lo = window[i]; }
        if (window[i] > hi) { hi = window[i]; }
    }
    ctx.window_span = hi - lo;
    ctx.net_counts = ctx.filtered_counts - ctx.zero_offset;
    if (!direction && ctx.window_span <= ctx.stable_band_counts) {
        if (stable_samples < WINDOW_SIZE) { ++stable_samples; }
    } else if (ctx.window_span > ctx.stable_band_counts || stable_samples < WINDOW_SIZE) {
        stable_samples = 0u;
    }
}

static void weigh_sample(int32_t med)
{
    filter_sample(med);
    int neg_track = (ctx.net_counts < 0 && ctx.net_counts >= ZERO_TRACK_NEG_COUNTS);
    int pos_track = (ctx.display_cg == 0 && ctx.net_counts > 0 && ctx.net_counts <= ZERO_TRACK_POS_COUNTS);
    if (stable_samples == WINDOW_SIZE && pills_counted == 0u && (neg_track || pos_track)) {
        if (++zero_ticks >= 8u) {
            int32_t step = ctx.net_counts / 8;
            if (step == 0) {
                step = (ctx.net_counts > 0) ? 1 : -1;
            }
            ctx.zero_offset += step;
            ctx.net_counts -= step;
            zero_ticks = 0u;
        }
    } else {
        zero_ticks = 0u;
    }
    ctx.weight_mg = counts_to_mg(ctx.net_counts);
    if (ctx.weight_mg >= -45 && ctx.weight_mg <= 45 && pills_counted == 0u) {
        ctx.weight_mg = 0;
    }
    int32_t delta = ctx.weight_mg - ctx.display_cg * 10;
    if (delta >= 20 || delta <= -20) {
        ctx.display_cg = (ctx.weight_mg + (ctx.weight_mg >= 0 ? 5 : -5)) / 10;
    }
    update_count();
    if (stable_samples < 3u) {
        ctx.state = SCALE_STATE_SETTLING;
        ctx.learned_notice = 0u;
    } else if (pills_counted >= target_count) {
        ctx.state = SCALE_STATE_TARGET_REACHED;
    } else {
        ctx.state = pills_counted ? SCALE_STATE_STABLE : SCALE_STATE_READY;
    }
}

uint32_t scale_process_sample(int32_t raw)
{
    if (ctx.state == SCALE_STATE_ADC_FAULT) { return 0u; }
    uint32_t old_count = pills_counted;
    int32_t old_cg = ctx.display_cg;
    scale_state_t old_state = ctx.state;
    uint8_t old_notice = ctx.learned_notice;
    ctx.raw_latest = raw;
    ++ctx.sample_count;
    med_buf[med_idx] = raw;
    med_idx = (med_idx + 1u) % 3u;
    if (med_fill < 3u) { ++med_fill; }
    int32_t med = med_fill == 3u ? median3(med_buf[0], med_buf[1], med_buf[2]) : raw;
    if (ctx.state == SCALE_STATE_TARE) { tare_sample(med); }
    else { weigh_sample(med); }

    uint32_t changes = 0u;
    if (old_count != pills_counted) {
        ctx.learned_notice = 0u;
        changes |= SCALE_CHG_COUNT;
    }
    if (old_cg != ctx.display_cg) { changes |= SCALE_CHG_WEIGHT; }
    if (old_state != ctx.state || old_notice != ctx.learned_notice) { changes |= SCALE_CHG_STATE; }
    int32_t delta = ctx.filtered_counts - last_raw;
    if (delta >= 25 || delta <= -25) {
        last_raw = ctx.filtered_counts;
        changes |= SCALE_CHG_RAW;
    }
    return changes;
}
