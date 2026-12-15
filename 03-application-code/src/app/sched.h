#ifndef SCHED_H
#define SCHED_H

#include <stdint.h>

#define SCHED_MAX_TASKS 8u

#define EVT_NONE       0u
#define EVT_ADC_SAMPLE (1u << 0)
#define EVT_UI_DIRTY   (1u << 1)
#define EVT_PRESET_REQ (1u << 3)
#define EVT_LEARN_REQ (1u << 4)
#define EVT_TARE_REQ   (1u << 2)

typedef void (*sched_fn_t)(uint32_t now_us, uint32_t fired_events);

typedef struct {
    const char *name;
    sched_fn_t  fn;
    uint32_t    period_us;
    uint32_t    budget_us;
    uint32_t    wait_events;
    uint32_t    last_run_us;
    uint32_t    run_count;
    uint32_t    last_exec_us;
    uint32_t    max_exec_us;
    uint32_t    budget_overruns;
    uint8_t     active;
} sched_task_t;

void                sched_init(void);
int                 sched_register(uint8_t prio,
                                   const char *name,
                                   sched_fn_t fn,
                                   uint32_t period_us,
                                   uint32_t budget_us,
                                   uint32_t wait_events);
void                sched_post_event(uint32_t event_bits);
uint32_t            sched_get_pending_events(void);
const sched_task_t *sched_get_task(uint8_t prio);
uint32_t            sched_get_max_cycle_us(void);
void                sched_tick_once(void);
_Noreturn void      sched_run_forever(void);

#endif
