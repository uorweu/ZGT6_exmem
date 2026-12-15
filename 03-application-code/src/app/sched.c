#include "sched.h"
#include "timebase.h"
#ifdef ENABLE_SYSVIEW
#include "sysview_port.h"
#endif

static sched_task_t sched_tasks[SCHED_MAX_TASKS];
static uint32_t     sched_pending_events;
static uint32_t     sched_max_cycle_us;
static uint32_t     sched_idle_loops;

void sched_init(void)
{
    for (uint32_t i = 0u; i < SCHED_MAX_TASKS; ++i) {
        sched_tasks[i].name            = (const char *)0;
        sched_tasks[i].fn              = (sched_fn_t)0;
        sched_tasks[i].period_us       = 0u;
        sched_tasks[i].budget_us       = 0u;
        sched_tasks[i].wait_events     = 0u;
        sched_tasks[i].last_run_us     = 0u;
        sched_tasks[i].run_count       = 0u;
        sched_tasks[i].last_exec_us    = 0u;
        sched_tasks[i].max_exec_us     = 0u;
        sched_tasks[i].budget_overruns = 0u;
        sched_tasks[i].active          = 0u;
    }
    sched_pending_events = 0u;
    sched_max_cycle_us   = 0u;
    sched_idle_loops     = 0u;
}

int sched_register(uint8_t prio,
                   const char *name,
                   sched_fn_t fn,
                   uint32_t period_us,
                   uint32_t budget_us,
                   uint32_t wait_events)
{
    if (prio >= SCHED_MAX_TASKS || fn == (sched_fn_t)0) {
        return -1;
    }

    uint32_t now = timebase_now_us();
    sched_task_t *t    = &sched_tasks[prio];
    t->name            = name;
    t->fn              = fn;
    t->period_us       = period_us;
    t->budget_us       = budget_us;
    t->wait_events     = wait_events;

    t->last_run_us     = (uint32_t)(now - period_us);
    t->run_count       = 0u;
    t->last_exec_us    = 0u;
    t->max_exec_us     = 0u;
    t->budget_overruns = 0u;
    t->active          = 1u;
    return 0;
}

void sched_post_event(uint32_t event_bits)
{
    sched_pending_events |= event_bits;
}

uint32_t sched_get_pending_events(void)
{
    return sched_pending_events;
}

const sched_task_t *sched_get_task(uint8_t prio)
{
    if (prio >= SCHED_MAX_TASKS) {
        return (const sched_task_t *)0;
    }
    return &sched_tasks[prio];
}

uint32_t sched_get_max_cycle_us(void)
{
    return sched_max_cycle_us;
}

void sched_tick_once(void)
{
    uint32_t now = timebase_now_us();

    for (uint32_t i = 0u; i < SCHED_MAX_TASKS; ++i) {
        sched_task_t *t = &sched_tasks[i];
        if (t->active == 0u) {
            continue;
        }

        uint32_t matched_events = sched_pending_events & t->wait_events;
        uint8_t  periodic_due   = 0u;
        if (t->period_us > 0u) {
            if (timebase_elapsed_us(t->last_run_us, now) >= t->period_us) {
                periodic_due = 1u;
            }
        }

        if (periodic_due == 0u && matched_events == 0u) {
            continue;
        }

        sched_pending_events &= ~matched_events;

        if (periodic_due != 0u) {

            uint32_t elapsed = timebase_elapsed_us(t->last_run_us, now);
            if (elapsed >= (t->period_us * 2u)) {
                t->last_run_us = now;
            } else {
                t->last_run_us += t->period_us;
            }
        }

        uint32_t t0 = timebase_now_us();
#ifdef ENABLE_SYSVIEW
        sysview_task_start((uint8_t)i);
#endif
        t->fn(t0, matched_events);
#ifdef ENABLE_SYSVIEW
        sysview_task_stop();
#endif
        uint32_t exec_us = timebase_elapsed_us(t0, timebase_now_us());

        t->run_count++;
        t->last_exec_us = exec_us;
        if (exec_us > t->max_exec_us) {
            t->max_exec_us = exec_us;
        }
        if (t->budget_us > 0u && exec_us > t->budget_us) {
            t->budget_overruns++;
        }
        if (exec_us > sched_max_cycle_us) {
            sched_max_cycle_us = exec_us;
        }

        return;
    }

    sched_idle_loops++;
#ifdef ENABLE_SYSVIEW
    sysview_enter_idle();
#endif
}

_Noreturn void sched_run_forever(void)
{
    for (;;) {
        sched_tick_once();
    }
}
