#ifndef INTERRUPTS_H
#define INTERRUPTS_H

#include "types.h"

static inline uint32_t interrupt_save(void) {
    uint32_t flags;
    __asm__ volatile ("pushf; pop %0; cli" : "=r"(flags) : : "memory");
    return flags;
}

static inline void interrupt_restore(uint32_t flags) {
    __asm__ volatile ("push %0; popf" : : "r"(flags) : "memory");
}

void interrupts_init(void);
void timer_acknowledge(void);
uint16_t kernel_code_selector(void);

#endif
