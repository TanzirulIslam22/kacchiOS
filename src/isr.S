.section .text

.global timer_isr
.extern scheduler_tick

timer_isr:
    pusha
    mov  %esp, %ecx
    push %ecx
    call scheduler_tick
    mov  %eax, %esp             /* context switch: swap stack pointer */
    popa
    iret

.global yield_isr
.extern scheduler_yield_switch

yield_isr:
    pusha
    mov  %esp, %ecx
    push %ecx
    call scheduler_yield_switch
    mov  %eax, %esp
    popa
    iret

.global unexpected_isr
.extern unexpected_interrupt

unexpected_isr:
    call unexpected_interrupt
1:  hlt
    jmp 1b
