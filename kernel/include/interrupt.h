/*
 * File: interrupt.h
 * Description: Catches CPU exceptions, such as a bad pointer, before they restart the computer.
 *
 * Future features:
 *   - Let drivers handle interrupts from their devices
 *   - Stop only the program that caused an exception, not the whole system
 */

#ifndef MILESOS_INTERRUPT_H
#define MILESOS_INTERRUPT_H

#include <stdint.h>

/*
 * What the CPU was doing when it was interrupted. interrupt.asm and the CPU
 * build this on the stack, so the order here has to match the order there.
 */
struct interrupt_frame {
    // Saved by interrupt.asm
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t vector; // Which exception or interrupt this is.

    // Saved by the CPU, except that interrupt.asm adds a 0 if there is no error code.
    uint64_t error_code;
    uint64_t rip, cs, rflags, rsp, ss;
};

// Explain a page fault and print every register, as part of an error report.
void interrupt_print_details(const struct interrupt_frame *frame);

// Start catching exceptions on this core. The segment table has to be set up first.
void interrupt_init(void);

// Use a bad pointer on purpose, to see whether that gets reported.
_Noreturn void interrupt_test(void);

#endif
