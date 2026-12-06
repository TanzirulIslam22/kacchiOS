#include "scheduler.h"
#include "process.h"
#include "memory.h"
#include "interrupts.h"
#include "serial.h"

static int      current_pid   = PROCESS_NONE;
static int      quantum_ticks = SCHED_DEFAULT_QUANTUM;
static int      quantum_left  = SCHED_DEFAULT_QUANTUM;
static int      started       = 0;
static uint32_t ticks_total   = 0;

void scheduler_init(void) {
    current_pid   = PROCESS_NONE;
    quantum_ticks = SCHED_DEFAULT_QUANTUM;
    quantum_left  = SCHED_DEFAULT_QUANTUM;
    ticks_total   = 0;
    started       = 0;
}

int scheduler_current_pid(void) {
    return current_pid;
}

uint32_t scheduler_ticks(void) {
    return ticks_total;
}

void scheduler_set_quantum(int ticks) {
    if (ticks < SCHED_MIN_QUANTUM) {
        ticks = SCHED_MIN_QUANTUM;
    }
    if (ticks > SCHED_MAX_QUANTUM) {
        ticks = SCHED_MAX_QUANTUM;
    }
    quantum_ticks = ticks;
    quantum_left  = ticks;
}

int scheduler_get_quantum(void) {
    return quantum_ticks;
}

static int pick_next_ready(void) {
    int best = PROCESS_NONE;
    int best_score = -1;
    int start = (current_pid == PROCESS_NONE) ? 0 : current_pid + 1;
    int k;

    for (k = 0; k < PROCESS_MAX; k++) {
        int i = (start + k) % PROCESS_MAX;
        struct process* p = process_get(i);
        int score;

        if (p == NULL || p->state != PROCESS_READY) {
            continue;
        }
        score = p->priority + p->wait_ticks / SCHED_AGING_STEP;
        if (score > best_score) {
            best_score = score;
            best = i;
        }
    }
    return best;
}

static void age_ready_processes(void) {
    int i;
    for (i = 0; i < PROCESS_MAX; i++) {
        struct process* p = process_get(i);
        if (p != NULL && p->state == PROCESS_READY) {
            p->wait_ticks++;
        }
    }
}

/* Keep keep_pid's stack intact while we are still running on it. */
static void cleanup_terminated(int keep_pid) {
    int i;
    for (i = 0; i < PROCESS_MAX; i++) {
        struct process* p = process_get(i);
        if (p != NULL && p->state == PROCESS_TERMINATED && i != keep_pid) {
            free_stack(p->stack_base);
            p->stack_base  = NULL;
            p->entry       = 0;
            p->has_message = 0;
            p->state       = PROCESS_TERMINATED;
            p->in_use      = 0;
        }
    }
}

static uint32_t schedule(uint32_t* frame, int from_timer) {
    int old;
    int runnable = 0;
    int next;

    if (started == 0) {
        return (uint32_t)frame;
    }

    old = current_pid;

    if (old != PROCESS_NONE) {
        struct process* p = process_get(old);
        if (p != NULL && p->state != PROCESS_TERMINATED) {
            p->saved_esp = (uint32_t)frame;
        }
        if (p != NULL && p->state == PROCESS_CURRENT) {
            runnable = 1;

            if (from_timer) {
                quantum_left--;
                if (quantum_left > 0) {
                    age_ready_processes();
                    cleanup_terminated(old);
                    return (uint32_t)frame;
                }
            }
        }
    }

    if (from_timer) {
        age_ready_processes();
    }
    cleanup_terminated(old);

    next = pick_next_ready();

    if (next == PROCESS_NONE) {
        if (runnable) {
            quantum_left = quantum_ticks;
            return (uint32_t)frame;
        }
        if (old == PROCESS_NONE) {
            return (uint32_t)frame;
        }
        serial_puts("scheduler: no runnable process - halting\n");
        for (;;) {
            __asm__ volatile ("hlt");
        }
    }

    if (runnable) {
        process_set_state(old, PROCESS_READY);
    }
    process_set_state(next, PROCESS_CURRENT);
    current_pid = next;
    process_get(next)->wait_ticks = 0;
    quantum_left = quantum_ticks;

    return process_get(next)->saved_esp;
}

uint32_t scheduler_tick(uint32_t* frame) {
    timer_acknowledge();
    ticks_total++;
    return schedule(frame, 1);
}

uint32_t scheduler_yield_switch(uint32_t* frame) {
    return schedule(frame, 0);
}

void scheduler_start(void) {
    started = 1;
    __asm__ volatile ("int $0x30");

    serial_puts("scheduler_start: no process to run\n");
    for (;;) {
        __asm__ volatile ("hlt");
    }
}

void scheduler_yield(void) {
    __asm__ volatile ("int $0x30");
}
