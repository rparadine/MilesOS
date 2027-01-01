/*
 * File: acpi.h
 * Description: Finds the ACPI tables, which the firmware uses to describe the PC's hardware.
 *
 * Future features:
 *   - Read the interrupt controllers, CPU cores, timers and PCI details
 *   - Turn the PC off, and react to the power button
 */

#ifndef MILESOS_ACPI_H
#define MILESOS_ACPI_H

#include <stdint.h>

// Every table starts with this. See the ACPI Specification, "System Description Table Header".
struct acpi_table {
    char signature[4]; // The table's name, without a zero byte at the end.
    uint32_t length;   // In bytes, including this header.
    uint8_t revision;
    uint8_t checksum; // Makes all bytes of the table add up to 0.
    char oem_id[6];
    char oem_table_id[8];
    uint32_t oem_revision;
    uint32_t creator_id;
    uint32_t creator_revision;
} __attribute__((packed));

// Find and check all tables. Broken ones are reported and left out. Call after boot_init.
void acpi_init(void);

/*
 * The first table with this name, such as "APIC", or NULL if there is none. The
 * whole length is safe to read, but what is inside the table is not checked.
 */
const struct acpi_table *acpi_find(const char *signature);

#endif
