#ifndef SCHEDULER_H
#define SCHEDULER_H

#include "types.h"

#define SCHED_DEFAULT_QUANTUM 5
#define SCHED_AGING_STEP      10
#define SCHED_MIN_QUANTUM     1
#define SCHED_MAX_QUANTUM     100

void scheduler_init(void);
void scheduler_start(void);
void scheduler_yield(void);

uint32_t scheduler_tick(uint32_t* frame);
uint32_t scheduler_yield_switch(uint32_t* frame);

int scheduler_current_pid(void);
void scheduler_set_quantum(int ticks);
int  scheduler_get_quantum(void);
uint32_t scheduler_ticks(void);

#endif
