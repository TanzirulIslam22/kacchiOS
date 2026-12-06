#include "interrupts.h"
#include "serial.h"
#include "io.h"

#define PIC_MASTER_CMD    0x20
#define PIC_MASTER_DATA   0x21
#define PIC_SLAVE_CMD     0xA0
#define PIC_SLAVE_DATA    0xA1
#define PIT_COMMAND       0x43
#define PIT_CHANNEL0_DATA 0x40
#define PIT_INPUT_HZ      1193182
#define TIMER_HZ          100

#define IDT_SIZE       256
#define TIMER_VECTOR   32
#define YIELD_VECTOR   48

void timer_isr(void);
void yield_isr(void);
void unexpected_isr(void);

struct idt_entry {
    uint16_t offset_lo;
    uint16_t selector;
    uint8_t  zero;
    uint8_t  flags;
    uint16_t offset_hi;
} __attribute__((packed));

struct idt_pointer {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed));

static struct idt_entry idt[IDT_SIZE];

uint16_t kernel_code_selector(void) {
    uint16_t cs;
    __asm__ volatile ("mov %%cs, %0" : "=r"(cs));
    return cs;
}

static void set_gate(int n, void (*handler)(void)) {
    uint32_t address = (uint32_t)handler;
    idt[n].offset_lo = (uint16_t)(address & 0xFFFF);
    idt[n].selector  = kernel_code_selector();
    idt[n].zero      = 0;
    idt[n].flags     = 0x8E;
    idt[n].offset_hi = (uint16_t)((address >> 16) & 0xFFFF);
}

/* Remap PIC IRQs to 32..47 and unmask only IRQ0 (timer). */
static void pic_remap(void) {
    outb(PIC_MASTER_CMD, 0x11);
    outb(PIC_SLAVE_CMD,  0x11);
    outb(PIC_MASTER_DATA, 0x20);
    outb(PIC_SLAVE_DATA,  0x28);
    outb(PIC_MASTER_DATA, 0x04);
    outb(PIC_SLAVE_DATA,  0x02);
    outb(PIC_MASTER_DATA, 0x01);
    outb(PIC_SLAVE_DATA,  0x01);

    outb(PIC_MASTER_DATA, 0xFE);
    outb(PIC_SLAVE_DATA,  0xFF);
}

static void pit_init(void) {
    uint16_t divisor = (uint16_t)(PIT_INPUT_HZ / TIMER_HZ);
    outb(PIT_COMMAND, 0x36);
    outb(PIT_CHANNEL0_DATA, (uint8_t)(divisor & 0xFF));
    outb(PIT_CHANNEL0_DATA, (uint8_t)((divisor >> 8) & 0xFF));
}

void interrupts_init(void) {
    struct idt_pointer pointer;
    int i;

    for (i = 0; i < IDT_SIZE; i++) {
        set_gate(i, unexpected_isr);
    }
    set_gate(TIMER_VECTOR, timer_isr);
    set_gate(YIELD_VECTOR, yield_isr);

    pointer.limit = (uint16_t)(sizeof(idt) - 1);
    pointer.base  = (uint32_t)&idt;
    __asm__ volatile ("lidt %0" : : "m"(pointer));

    pic_remap();
    pit_init();

    __asm__ volatile ("sti");
}

void timer_acknowledge(void) {
    outb(PIC_MASTER_CMD, 0x20);
}

void unexpected_interrupt(void) {
    serial_puts("\nUnexpected interrupt - kernel halted!\n");
    __asm__ volatile ("cli");
    for (;;) {
        __asm__ volatile ("hlt");
    }
}
