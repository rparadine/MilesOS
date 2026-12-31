/*
 * File: cpu_features.h
 * Description: Finds out what the CPU is called and what it can do.
 *
 * Future features:
 *   - Tell fast and efficient cores apart
 */

#ifndef MILESOS_CPU_FEATURES_H
#define MILESOS_CPU_FEATURES_H

#include <stdbool.h>

enum cpu_feature {
    // Memory
    CPU_NX,       // Can mark memory as data only, so that it cannot run as code.
    CPU_PGE,      // Can keep kernel pages in its page cache when switching programs.
    CPU_PAT,      // Can choose how each page is cached.
    CPU_PCID,     // Can keep the cached pages of several programs apart.
    CPU_1GB_PAGE, // Can map 1 GiB with one page table entry.

    // Protection
    CPU_SMEP, // Can stop the kernel from running a program's code.
    CPU_SMAP, // Can stop the kernel from using a program's memory by accident.
    CPU_UMIP, // Can keep programs from finding out where kernel tables are.

    // Interrupts and time
    CPU_APIC,
    CPU_X2APIC,
    CPU_ARAT, // The APIC timer keeps running while the CPU sleeps.
    CPU_TSC,
    CPU_TSC_DEADLINE,  // The APIC timer can go off at a chosen TSC value.
    CPU_INVARIANT_TSC, // The TSC always runs at the same speed.

    // User programs
    CPU_SYSCALL,
    CPU_FSGSBASE, // Can change FS and GS addresses without an MSR.
    CPU_FXSR,     // Can save the floating point and SSE registers.
    CPU_XSAVE,    // The same, and AVX registers too.
    CPU_SSE,
    CPU_SSE2,
    CPU_AVX,
    CPU_AVX2,

    // Random numbers and encryption
    CPU_RDRAND,
    CPU_RDSEED,
    CPU_AES,

    CPU_HYPERVISOR, // Not a real computer, but a virtual machine such as QEMU.
    CPU_FEATURE_COUNT
};

// Ask the CPU what it can do. Every core of a PC gives the same answer.
void cpu_features_init(void);

// Whether the CPU has a feature. Always false before cpu_features_init.
bool cpu_has(enum cpu_feature feature);

// Print the CPU's name, and its features as debug messages.
void cpu_features_log(void);

// Whether the CPU has everything that MilesOS cannot do without. If not, explain what is missing.
bool cpu_features_check(void);

#endif
