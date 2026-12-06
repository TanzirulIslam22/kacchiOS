#ifndef MEMORY_H
#define MEMORY_H

#include "types.h"

#define STACK_POOL_SLOTS  16
#define STACK_SLOT_SIZE   8192
#define HEAP_TOTAL_SIZE   (8 * 1024 * 1024)

void memory_init(void);

void* allocate_stack(uint32_t size);
void  free_stack(void* stack_base);

void* allocate_heap(uint32_t size);
void  free_heap(void* ptr);

uint32_t stack_free_slots(void);
uint32_t heap_free_bytes(void);
uint32_t heap_used_bytes(void);

#endif
