/*
 * File: cpu.h
 * Description: Declares the data each CPU core has to itself, and the small CPU operations that
 *              C code cannot do on its own.
 *
 * Future features:
 *   - Sleep until the next interrupt when there is nothing to do
 *   - Save and restore floating point registers for user programs
 */

#ifndef MILESOS_CPU_H
#define MILESOS_CPU_H

#include "gdt.h"

#include <stdint.h>

// What a CPU core keeps to itself. Other cores should leave it alone.
struct cpu {
    struct cpu *self; // Has to be first. See cpu_current.
    uint64_t gdt[GDT_ENTRY_COUNT];
    struct task_state task_state;
    uint8_t fault_stacks[FAULT_STACK_COUNT][FAULT_STACK_SIZE] __attribute__((aligned(16)));
};

// Set up the core this runs on. cpu_current only works after this.
void cpu_init(void);

/*
 * Make this core enforce memory permissions, for the kernel too. Has to run after
 * cpu_features_check, because it relies on the required features.
 */
void cpu_protect_memory(void);

// The data of the core this runs on.
static inline struct cpu *cpu_current(void)
{
    struct cpu *cpu;

    // GS cannot be read as a pointer directly, so the data starts with its own address.
    __asm__ volatile("movq %%gs:0, %0" : "=r"(cpu));
    return cpu;
}

// Read one of the CPU's model-specific registers, which hold its settings.
static inline uint64_t cpu_read_msr(uint32_t msr)
{
    uint32_t low;
    uint32_t high;

    __asm__ volatile("rdmsr" : "=a"(low), "=d"(high) : "c"(msr));
    return (uint64_t)high << 32 | low;
}

// Change one of them.
static inline void cpu_write_msr(uint32_t msr, uint64_t value)
{
    uint32_t low = (uint32_t)value;
    uint32_t high = (uint32_t)(value >> 32);

    __asm__ volatile("wrmsr" : : "c"(msr), "a"(low), "d"(high));
}

// What the CPUID instruction answers.
struct cpu_id {
    uint32_t eax, ebx, ecx, edx;
};

// Ask the CPU a question about itself. Use cpu_has to find out about a feature.
void cpu_id(uint32_t leaf, uint32_t subleaf, struct cpu_id *result);

// Stop hardware from interrupting this CPU.
void cpu_disable_interrupts(void);

// The address whose use caused the last page fault. Each new one replaces it.
uint64_t cpu_page_fault_address(void);

// The physical address of the top page table. The lowest 12 bits are settings.
uint64_t cpu_page_table(void);

// Turn interrupts off and stops the CPU permanently.
_Noreturn void cpu_halt_forever(void);

#endif
