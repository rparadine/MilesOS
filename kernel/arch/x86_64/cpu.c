/*
 * File: cpu.c
 * Description: Gives the CPU its own data and a quick way to find it, and turns on its protections.
 *
 * The GS register holds the address of the running core's data. Each core has its
 * own GS, so the same code finds different data depending on where it runs.
 *
 * Future features:
 *   - Set up the other CPU cores
 *   - Switch GS when a user program enters or leaves the kernel
 */

#include "cpu.h"
#include "cpu_features.h"
#include "gdt.h"
#include "log.h"
#include "panic.h"

#include <stddef.h>
#include <stdint.h>

// The setting that holds the GS address. See the Intel SDM Volume 4, "IA32_GS_BASE".
#define MSR_GS_BASE 0xC0000101

/*
 * Bits that turn on protections. See the Intel SDM Volume 3A, "Control Registers",
 * and "IA32_EFER" in Volume 4 for the last one.
 */
#define CR0_WRITE_PROTECT (1ULL << 16) // The kernel cannot change read-only pages either.
#define CR4_PGE           (1ULL << 7)
#define CR4_UMIP          (1ULL << 11)
#define CR4_SMEP          (1ULL << 20)
#define CR4_SMAP          (1ULL << 21)
#define MSR_EFER          0xC0000080
#define EFER_NX           (1ULL << 11)

// cpu_current reads the first 8 bytes at GS.
_Static_assert(offsetof(struct cpu, self) == 0, "cpu_current needs this first");

// The core that starts the kernel. It needs this before memory can be allocated.
static struct cpu first_cpu;

void cpu_init(void)
{
    first_cpu.self = &first_cpu;
    gdt_init(&first_cpu);

    // Last, because loading a segment table clears GS.
    cpu_write_msr(MSR_GS_BASE, (uint64_t)&first_cpu);
    ASSERT_ALWAYS(cpu_current() == &first_cpu);
}

static uint64_t read_cr0(void)
{
    uint64_t value;

    __asm__ volatile("movq %%cr0, %0" : "=r"(value));
    return value;
}

static void write_cr0(uint64_t value)
{
    __asm__ volatile("movq %0, %%cr0" : : "r"(value) : "memory");
}

static uint64_t read_cr4(void)
{
    uint64_t value;

    __asm__ volatile("movq %%cr4, %0" : "=r"(value));
    return value;
}

static void write_cr4(uint64_t value)
{
    __asm__ volatile("movq %0, %%cr4" : : "r"(value) : "memory");
}

void cpu_protect_memory(void)
{
    // The bootloader may have turned some of these on already.
    uint64_t cr4 = read_cr4() | CR4_PGE;

    // Setting a bit that the CPU does not know causes an exception.
    if (cpu_has(CPU_SMEP)) {
        cr4 |= CR4_SMEP;
    }
    if (cpu_has(CPU_SMAP)) {
        cr4 |= CR4_SMAP;
    }
    if (cpu_has(CPU_UMIP)) {
        cr4 |= CR4_UMIP;
    }
    cpu_write_msr(MSR_EFER, cpu_read_msr(MSR_EFER) | EFER_NX);
    write_cr0(read_cr0() | CR0_WRITE_PROTECT);
    write_cr4(cr4);

    kprintf(LOG_DEBUG, "memory protections: nx wp pge%s%s%s", cr4 & CR4_SMEP ? " smep" : "",
            cr4 & CR4_SMAP ? " smap" : "", cr4 & CR4_UMIP ? " umip" : "");
}
