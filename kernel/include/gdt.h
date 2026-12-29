/*
 * File: gdt.h
 * Description: Sets up the segment table, which tells the CPU what kernel and user code may do,
 *              and the stacks for serious faults.
 *
 * Future features:
 *   - Choose the stack to use when a user program enters the kernel
 */

#ifndef MILESOS_GDT_H
#define MILESOS_GDT_H

#include <stdint.h>

struct cpu;

/*
 * Values for the segment registers.
 * The user ones also carry the privilege level they are used with, which is 3.
 *
 * SYSCALL expects kernel data right after kernel code, and SYSRET
 * expects user code right after user data. See the pages for both
 * instructions in the Intel SDM Volume 2B.
 */
#define GDT_KERNEL_CODE 0x08
#define GDT_KERNEL_DATA 0x10
#define GDT_USER_DATA (0x18 | 3)
#define GDT_USER_CODE (0x20 | 3)
#define GDT_TASK_STATE 0x28

// The empty first entry, the five above, and a second half for the task state.
#define GDT_ENTRY_COUNT 7

/*
 * Faults that get a stack of their own, because they can happen when the normal
 * one is broken or half set up. The CPU counts these from 1.
 */
#define FAULT_STACK_DOUBLE_FAULT  1
#define FAULT_STACK_NMI           2
#define FAULT_STACK_MACHINE_CHECK 3
#define FAULT_STACK_COUNT         3
#define FAULT_STACK_SIZE          0x4000

// Where the CPU finds its stacks. See the Intel SDM Volume 3A, "64-Bit TSS".
struct task_state {
    uint32_t reserved0;
    uint64_t privilege_stacks[3]; // For entering the kernel from a user program. Not needed yet.
    uint64_t reserved1;
    uint64_t fault_stacks[7]; // The CPU calls this the interrupt stack table (IST).
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t port_permissions; // Where the list of I/O ports that programs may use starts.
} __attribute__((packed));

_Static_assert(sizeof(struct task_state) == 104, "the CPU defines this layout");

// Give a core its own segment table and fault stacks. Has to run on that core.
void gdt_init(struct cpu *cpu);

#endif
