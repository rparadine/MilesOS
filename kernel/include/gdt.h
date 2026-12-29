/*
 * File: gdt.h
 * Description: Sets up the segment table, which tells the CPU what kernel and user code may do.
 *
 * Future features:
 *   - Give serious faults their own stacks, so that they can always be reported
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

// Replace the bootloader's segment table with our own.
void gdt_init(void);

#endif
