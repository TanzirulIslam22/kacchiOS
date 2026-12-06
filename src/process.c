#include "process.h"
#include "memory.h"
#include "scheduler.h"
#include "interrupts.h"
#include "serial.h"
#include "string.h"

static struct process process_table[PROCESS_MAX];

void process_table_init(void) {
    int i;
    for (i = 0; i < PROCESS_MAX; i++) {
        process_table[i].in_use      = 0;
        process_table[i].pid         = i;
        process_table[i].state       = PROCESS_TERMINATED;
        process_table[i].stack_base  = NULL;
        process_table[i].saved_esp   = 0;
        process_table[i].priority    = 0;
        process_table[i].wait_ticks  = 0;
        process_table[i].has_message = 0;
        process_table[i].name[0]     = '\0';
        process_table[i].entry       = 0;
    }
}

static void copy_name(char* dest, const char* src) {
    int i;
    for (i = 0; i < PROCESS_NAME_MAX - 1 && src[i] != '\0'; i++) {
        dest[i] = src[i];
    }
    dest[i] = '\0';
}

void process_trampoline(void);

static void build_initial_stack(struct process* p) {
    uint32_t* top = (uint32_t*)((uint32_t)(p->stack_base + p->stack_size)
                                & ~(uint32_t)15);
    int i;

    *--top = 0x202;                       /* EFLAGS: IF=1 (interrupts enabled) */
    *--top = kernel_code_selector();
    *--top = (uint32_t)process_trampoline;
    for (i = 0; i < 8; i++) {
        *--top = 0;
    }
    p->saved_esp = (uint32_t)top;
}

int process_create(const char* name, void (*entry)(void),
                   uint32_t stack_size, int priority) {
    uint32_t flags;
    struct process* p;
    int i;

    flags = interrupt_save();

    if (stack_size == 0 || stack_size > STACK_SLOT_SIZE) {
        serial_puts("process_create: bad stack size (max 8192 bytes)\n");
        interrupt_restore(flags);
        return -1;
    }

    for (i = 0; i < PROCESS_MAX; i++) {
        if (process_table[i].in_use == 0) {
            break;
        }
    }
    if (i == PROCESS_MAX) {
        serial_puts("process_create: process table is full\n");
        interrupt_restore(flags);
        return -1;
    }

    {
        uint8_t* stack = allocate_stack(stack_size);
        if (stack == NULL) {
            serial_puts("process_create: no free stack slot\n");
            interrupt_restore(flags);
            return -1;
        }
        process_table[i].stack_base = stack;
    }

    p = &process_table[i];
    p->pid         = i;
    p->entry       = entry;
    p->stack_size  = STACK_SLOT_SIZE;
    p->priority    = priority;
    p->wait_ticks  = 0;
    p->has_message = 0;
    p->mailbox[0]  = '\0';
    copy_name(p->name, name);
    build_initial_stack(p);

    /* Expose to scheduler only after setup is complete. */
    p->state  = PROCESS_READY;
    p->in_use = 1;

    interrupt_restore(flags);
    return i;
}

struct process* process_get(int pid) {
    if (pid < 0 || pid >= PROCESS_MAX) {
        return NULL;
    }
    if (process_table[pid].in_use == 0) {
        return NULL;
    }
    return &process_table[pid];
}

int process_set_state(int pid, int state) {
    struct process* p = process_get(pid);

    if (p == NULL) {
        return -1;
    }
    if (p->state == state) {
        return 0;
    }

    switch (state) {
    case PROCESS_CURRENT:
        if (p->state != PROCESS_READY) return -1;
        break;
    case PROCESS_READY:
        if (p->state != PROCESS_CURRENT &&
            p->state != PROCESS_BLOCKED) return -1;
        break;
    case PROCESS_BLOCKED:
        if (p->state != PROCESS_CURRENT) return -1;
        break;
    case PROCESS_TERMINATED:
        if (p->state == PROCESS_TERMINATED) return -1;
        break;
    default:
        return -1;
    }

    p->state = state;
    return 0;
}

void process_exit(void) {
    int pid = process_current_pid();

    if (process_get(pid) != NULL) {
        process_set_state(pid, PROCESS_TERMINATED);
    }

    scheduler_yield();

    serial_puts("process_exit: returned after yield, halting\n");
    for (;;) {
        __asm__ volatile ("hlt");
    }
}

int process_terminate(int pid) {
    uint32_t flags;
    int result = 0;

    flags = interrupt_save();

    if (process_get(pid) == NULL) {
        interrupt_restore(flags);
        return -1;
    }
    if (pid == 0) {
        interrupt_restore(flags);
        return -1;
    }
    if (process_get(pid)->state == PROCESS_TERMINATED) {
        interrupt_restore(flags);
        return -1;
    }

    if (pid == process_current_pid()) {
        interrupt_restore(flags);
        process_exit();
        return 0;
    }

    result = process_set_state(pid, PROCESS_TERMINATED);
    interrupt_restore(flags);
    return result;
}

int process_current_pid(void) {
    return scheduler_current_pid();
}

int process_get_state(int pid) {
    struct process* p = process_get(pid);
    if (p == NULL) {
        return -1;
    }
    return p->state;
}

const char* process_get_name(int pid) {
    struct process* p = process_get(pid);
    if (p == NULL) {
        return NULL;
    }
    return p->name;
}

uint32_t process_get_stack_size(int pid) {
    struct process* p = process_get(pid);
    if (p == NULL) {
        return 0;
    }
    return p->stack_size;
}

int process_count(void) {
    uint32_t flags = interrupt_save();
    int i, count = 0;
    for (i = 0; i < PROCESS_MAX; i++) {
        if (process_table[i].in_use) {
            count++;
        }
    }
    interrupt_restore(flags);
    return count;
}

void process_trampoline(void) {
    struct process* p = process_get(process_current_pid());

    if (p != NULL && p->entry != NULL) {
        p->entry();
    }
    process_exit();
}

int ipc_send(int to_pid, const char* msg) {
    uint32_t flags;
    struct process* p;
    int i;

    flags = interrupt_save();

    p = process_get(to_pid);
    if (p == NULL || msg == NULL) {
        interrupt_restore(flags);
        return -1;
    }
    if (p->state == PROCESS_TERMINATED) {
        interrupt_restore(flags);
        return -1;
    }
    if (p->has_message) {
        serial_puts("ipc_send: receiver mailbox is full\n");
        interrupt_restore(flags);
        return -1;
    }

    for (i = 0; i < PROCESS_IPC_MSG_MAX - 1 && msg[i] != '\0'; i++) {
        p->mailbox[i] = msg[i];
    }
    p->mailbox[i] = '\0';
    p->has_message = 1;

    if (p->state == PROCESS_BLOCKED) {
        process_set_state(to_pid, PROCESS_READY);
    }

    interrupt_restore(flags);
    return 0;
}

int ipc_receive(char* buf, uint32_t bufsize) {
    uint32_t flags;
    struct process* p;
    int i;

    if (buf == NULL || bufsize == 0) {
        return 0;
    }

    flags = interrupt_save();

    p = process_get(process_current_pid());
    if (p == NULL || p->has_message == 0) {
        interrupt_restore(flags);
        return 0;
    }

    for (i = 0; i < PROCESS_IPC_MSG_MAX - 1 && p->mailbox[i] != '\0'
                && (uint32_t)(i + 1) < bufsize; i++) {
        buf[i] = p->mailbox[i];
    }
    buf[i] = '\0';
    p->has_message = 0;

    interrupt_restore(flags);
    return 1;
}

int ipc_receive_wait(char* buf, uint32_t bufsize) {
    int pid = process_current_pid();
    struct process* p;

    if (buf == NULL || bufsize == 0) {
        return 0;
    }

    for (;;) {
        uint32_t flags = interrupt_save();

        p = process_get(pid);
        if (p == NULL) {
            interrupt_restore(flags);
            return 0;
        }

        if (p->has_message) {
            int i;
            for (i = 0; i < PROCESS_IPC_MSG_MAX - 1 && p->mailbox[i] != '\0'
                        && (uint32_t)(i + 1) < bufsize; i++) {
                buf[i] = p->mailbox[i];
            }
            buf[i] = '\0';
            p->has_message = 0;
            interrupt_restore(flags);
            return 1;
        }

        process_set_state(pid, PROCESS_BLOCKED);
        interrupt_restore(flags);
        scheduler_yield();
    }
}
