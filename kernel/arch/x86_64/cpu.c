/*
 * File: cpu.c
 * Description: Gives the CPU its own data, and a quick way to find it.
 *
 * The GS register holds the address of the running core's data. Each core has its
 * own GS, so the same code finds different data depending on where it runs.
 *
 * Future features:
 *   - Set up the other CPU cores
 *   - Switch GS when a user program enters or leaves the kernel
 */

#include "cpu.h"
#include "gdt.h"
#include "panic.h"

#include <stddef.h>
#include <stdint.h>

// The setting that holds the GS address. See the Intel SDM Volume 4, "IA32_GS_BASE".
#define MSR_GS_BASE 0xC0000101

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
