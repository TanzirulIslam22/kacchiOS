#include "memory.h"
#include "serial.h"
#include "interrupts.h"

static uint32_t stack_pool[STACK_POOL_SLOTS][STACK_SLOT_SIZE / 4];
static uint8_t  stack_used[STACK_POOL_SLOTS];

struct mem_block {
    uint32_t size;
    uint32_t in_use;
    struct mem_block* next;
    struct mem_block* prev;
};

#define HEAP_ALIGN 16
#define MIN_SPARE  32

extern char __kernel_end[];

static struct mem_block* heap_first = NULL;
static uint8_t* heap_end = NULL;

static uint32_t align_up(uint32_t size) {
    return (size + (HEAP_ALIGN - 1)) & ~(uint32_t)(HEAP_ALIGN - 1);
}

static void* payload_of(struct mem_block* block) {
    return (void*)((uint8_t*)block + sizeof(struct mem_block));
}

void memory_init(void) {
    uint32_t i;

    for (i = 0; i < STACK_POOL_SLOTS; i++) {
        stack_used[i] = 0;
    }

    uint8_t* start = (uint8_t*)(((uint32_t)__kernel_end + (HEAP_ALIGN - 1))
                                & ~(uint32_t)(HEAP_ALIGN - 1));
    heap_end = start + HEAP_TOTAL_SIZE;

    if ((uint32_t)heap_end > 60 * 1024 * 1024) {
        serial_puts("memory_init: WARNING heap end beyond 60MB\n");
    }

    heap_first = (struct mem_block*)start;
    heap_first->size   = HEAP_TOTAL_SIZE - sizeof(struct mem_block);
    heap_first->in_use = 0;
    heap_first->next   = NULL;
    heap_first->prev   = NULL;
}

void* allocate_stack(uint32_t size) {
    uint32_t flags;
    uint32_t i;

    if (size == 0 || size > STACK_SLOT_SIZE) {
        return NULL;
    }

    flags = interrupt_save();
    for (i = 0; i < STACK_POOL_SLOTS; i++) {
        if (stack_used[i] == 0) {
            stack_used[i] = 1;
            interrupt_restore(flags);
            return &stack_pool[i][0];
        }
    }

    interrupt_restore(flags);
    return NULL;
}

void free_stack(void* stack_base) {
    uint32_t flags;
    uint8_t* p;
    uint32_t offset;
    uint32_t index;

    if (stack_base == NULL) {
        return;
    }

    flags = interrupt_save();

    p = (uint8_t*)stack_base;
    if (p < (uint8_t*)stack_pool ||
        p >= (uint8_t*)stack_pool + sizeof(stack_pool)) {
        serial_puts("free_stack: invalid pointer ignored\n");
        interrupt_restore(flags);
        return;
    }

    offset = (uint32_t)(p - (uint8_t*)stack_pool);
    if (offset % STACK_SLOT_SIZE != 0) {
        serial_puts("free_stack: pointer is not a stack base\n");
        interrupt_restore(flags);
        return;
    }

    index = offset / STACK_SLOT_SIZE;
    if (stack_used[index] == 0) {
        serial_puts("free_stack: double free ignored\n");
        interrupt_restore(flags);
        return;
    }

    stack_used[index] = 0;
    interrupt_restore(flags);
}

uint32_t stack_free_slots(void) {
    uint32_t flags = interrupt_save();
    uint32_t i, free_count = 0;
    for (i = 0; i < STACK_POOL_SLOTS; i++) {
        if (stack_used[i] == 0) {
            free_count++;
        }
    }
    interrupt_restore(flags);
    return free_count;
}

void* allocate_heap(uint32_t size) {
    uint32_t flags;
    struct mem_block* block;

    if (size == 0) {
        return NULL;
    }
    size = align_up(size);

    flags = interrupt_save();

    for (block = heap_first; block != NULL; block = block->next) {
        if (block->in_use == 0 && block->size >= size) {
            if (block->size >= size + sizeof(struct mem_block) + MIN_SPARE) {
                struct mem_block* rest;
                uint32_t rest_size = block->size - size - sizeof(struct mem_block);

                rest = (struct mem_block*)((uint8_t*)payload_of(block) + size);
                rest->size   = rest_size;
                rest->in_use = 0;
                rest->next   = block->next;
                rest->prev   = block;
                if (rest->next != NULL) {
                    rest->next->prev = rest;
                }
                block->next = rest;
                block->size = size;
            }

            block->in_use = 1;
            interrupt_restore(flags);
            return payload_of(block);
        }
    }

    interrupt_restore(flags);
    return NULL;
}

void free_heap(void* ptr) {
    uint32_t flags;
    struct mem_block* block;
    struct mem_block* found = NULL;
    uint8_t* p;

    if (ptr == NULL) {
        return;
    }

    flags = interrupt_save();
    p = (uint8_t*)ptr;

    if (p < (uint8_t*)heap_first || p >= heap_end) {
        serial_puts("free_heap: invalid pointer ignored\n");
        interrupt_restore(flags);
        return;
    }

    for (block = heap_first; block != NULL; block = block->next) {
        if ((uint8_t*)payload_of(block) == p) {
            found = block;
            break;
        }
    }
    if (found == NULL) {
        serial_puts("free_heap: pointer is not a heap block\n");
        interrupt_restore(flags);
        return;
    }

    if (found->in_use == 0) {
        serial_puts("free_heap: double free ignored\n");
        interrupt_restore(flags);
        return;
    }

    found->in_use = 0;

    /* Coalesce with adjacent free blocks. */
    if (found->next != NULL && found->next->in_use == 0) {
        struct mem_block* next = found->next;
        found->size += sizeof(struct mem_block) + next->size;
        found->next = next->next;
        if (next->next != NULL) {
            next->next->prev = found;
        }
    }

    if (found->prev != NULL && found->prev->in_use == 0) {
        struct mem_block* prev = found->prev;
        prev->size += sizeof(struct mem_block) + found->size;
        prev->next = found->next;
        if (found->next != NULL) {
            found->next->prev = prev;
        }
    }

    interrupt_restore(flags);
}

uint32_t heap_free_bytes(void) {
    uint32_t flags = interrupt_save();
    struct mem_block* block;
    uint32_t total = 0;
    for (block = heap_first; block != NULL; block = block->next) {
        if (block->in_use == 0) {
            total += block->size;
        }
    }
    interrupt_restore(flags);
    return total;
}

uint32_t heap_used_bytes(void) {
    uint32_t flags = interrupt_save();
    struct mem_block* block;
    uint32_t total = 0;
    for (block = heap_first; block != NULL; block = block->next) {
        if (block->in_use != 0) {
            total += block->size;
        }
    }
    interrupt_restore(flags);
    return total;
}
