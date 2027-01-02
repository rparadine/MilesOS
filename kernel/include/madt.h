/*
 * File: madt.h
 * Description: Describes the CPU cores and interrupt controllers, as listed in an ACPI table
 * called the MADT.
 *
 * Every CPU core has a local APIC, which passes interrupts to that core. Devices
 * are connected to an I/O APIC, which sends their interrupts to the local APICs.
 * Each input of an I/O APIC has a number, unique in the whole PC, that ACPI calls
 * a global system interrupt (GSI).
 *
 * Future features:
 *   - Read non-maskable interrupts that arrive through an I/O APIC
 */

#ifndef MILESOS_MADT_H
#define MILESOS_MADT_H

#include "boot.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MADT_MAX_CPUS     BOOT_MAX_CPUS
#define MADT_MAX_IO_APICS 16
#define MADT_ISA_IRQS     16
#define MADT_NO_NMI       0xFF

struct madt_cpu {
    uint32_t acpi_id;
    uint32_t lapic_id;
    uint8_t nmi_pin; // The local APIC input for hardware failures: 0, 1 or MADT_NO_NMI.
    bool nmi_active_low;
};

struct madt_io_apic {
    uint64_t phys;
    uint32_t id;
    uint32_t first_gsi; // The number of its first input. It knows itself how many it has.
};

// Where to find an interrupt of the original PC, such as 1 for the keyboard.
struct madt_isa_irq {
    uint32_t gsi;
    bool active_low;
    bool level_triggered; // Otherwise edge-triggered.
};

struct madt {
    uint64_t lapic_phys;  // 0 if unknown
    bool has_legacy_pics; // The two old 8259 controllers, which have to be turned off.

    size_t cpu_count; // Only cores that can be used
    struct madt_cpu cpus[MADT_MAX_CPUS];

    size_t io_apic_count;
    struct madt_io_apic io_apics[MADT_MAX_IO_APICS];

    struct madt_isa_irq isa_irqs[MADT_ISA_IRQS];
};

// Filled in by madt_init, and never changed after that.
extern struct madt madt;

// Read the table, and print a summary. Call after acpi_init.
void madt_init(void);

#endif
