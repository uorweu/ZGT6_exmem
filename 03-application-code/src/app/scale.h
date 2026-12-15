#ifndef SCALE_H
#define SCALE_H

#include <stdint.h>

typedef enum {
    SCALE_STATE_TARE = 0,
    SCALE_STATE_READY,
    SCALE_STATE_SETTLING,
    SCALE_STATE_STABLE,
    SCALE_STATE_TARGET_REACHED,
    SCALE_STATE_ADC_FAULT
} scale_state_t;

typedef struct {
    const char *name;
    uint32_t    pill_weight_mg;
    uint32_t    target_pills;
} pill_preset_t;

typedef struct {

    int32_t  counts_per_gram;
    int32_t  counts_per_100g;
    int32_t  stable_band_counts;
    uint32_t active_preset_idx;

    int32_t       zero_offset;
    int32_t       raw_latest;
    int32_t       filtered_counts;
    int32_t       net_counts;
    int32_t       window_span;
    int32_t       weight_mg;
    int32_t       display_cg;
    uint32_t      counts_per_pill_q8;
    uint8_t       learned_notice;
    uint32_t      sample_count;
    scale_state_t state;
} scale_context_t;

extern uint32_t target_count;
extern uint32_t pills_counted;

void                   scale_init(int adc_ok);
void                   scale_request_tare(void);
int                    scale_learn_ten(void);
void                   scale_select_preset(uint32_t idx);
const pill_preset_t   *scale_get_preset(void);
const scale_context_t *scale_get_context(void);

#define SCALE_CHG_COUNT  (1u << 0)
#define SCALE_CHG_WEIGHT (1u << 1)
#define SCALE_CHG_RAW    (1u << 2)
#define SCALE_CHG_STATE  (1u << 3)

uint32_t scale_process_sample(int32_t raw_sample);

#endif
