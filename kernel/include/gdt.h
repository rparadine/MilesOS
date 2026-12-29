/*
 * File: gdt.h
 * Description: Sets up the segment table, which tells the CPU what kernel and user code may do,
 *              and the stacks for serious faults.
 *
 * Future features:
 *   - Choose the stack to use when a user program enters the kernel
 *   - Give every CPU core its own table
 */

#ifndef MILESOS_GDT_H
#define MILESOS_GDT_H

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

/*
 * Faults that get a stack of their own, because they can happen when the normal
 * one is broken or half set up. The CPU counts these from 1.
 */
#define FAULT_STACK_DOUBLE_FAULT  1
#define FAULT_STACK_NMI           2
#define FAULT_STACK_MACHINE_CHECK 3
#define FAULT_STACK_COUNT         3

// Replace the bootloader's segment table with our own, and set up the fault stacks.
void gdt_init(void);

#endif
