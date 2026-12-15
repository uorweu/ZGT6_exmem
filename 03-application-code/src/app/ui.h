#ifndef UI_H
#define UI_H

#include <stdint.h>

#define UI_DIRTY_HEADER    (1u << 0)
#define UI_DIRTY_COUNT     (1u << 1)
#define UI_DIRTY_WEIGHT    (1u << 2)
#define UI_DIRTY_RAW       (1u << 3)
#define UI_DIRTY_STATUS    (1u << 4)
#define UI_DIRTY_TELEMETRY (1u << 5)
#define UI_DIRTY_MEM       (1u << 6)
#define UI_DIRTY_ALL       0x7Fu

void     ui_init(int adc_ok, const uint8_t adc_regs[4]);
void     ui_mark_dirty(uint32_t dirty_bits);
uint32_t ui_has_pending_work(void);
#define UI_SLICE_PENDING 1u
#define UI_SLICE_SENT    2u
#define UI_SLICE_FAILED  4u

uint32_t ui_render_one_slice(void);

#endif
