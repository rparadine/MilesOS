/*
 * File: gdt.c
 * Description: Builds the segment table (GDT) and makes the CPU use it.
 *
 * In 64-bit mode, segments no longer divide up memory. The CPU ignores their
 * start and size, so those are left at 0. What remains is whether code runs as
 * the kernel or as a user program, and that it is 64-bit.
 *
 * Future features:
 *   - Give serious faults their own stacks, so that they can always be reported
 *   - Give every CPU core its own table
 */

#include "gdt.h"

#include <stdint.h>

// See the Intel SDM Volume 3A Section 3.4.5.
#define ACCESSED   (1ULL << 40)     // Set in advance, so the CPU never has to write to the table.
#define WRITABLE   (1ULL << 41)     // For data. In code entries, this bit means readable.
#define READABLE   (1ULL << 41)
#define EXECUTABLE (1ULL << 43)
#define CODE_DATA  (1ULL << 44)     // An ordinary segment, not a special system one.
#define USER       (3ULL << 45)     // Privilege level 3 (kernel's level is 0).
#define PRESENT    (1ULL << 47)
#define CODE_64BIT (1ULL << 53)

#define CODE_ENTRY (PRESENT | CODE_DATA | EXECUTABLE | READABLE | ACCESSED | CODE_64BIT)
#define DATA_ENTRY (PRESENT | CODE_DATA | WRITABLE | ACCESSED)

// Turns a segment register value into a position in the array.
#define INDEX(selector) ((selector) / 8)

_Static_assert(GDT_KERNEL_DATA == GDT_KERNEL_CODE + 8, "SYSCALL needs this order");
_Static_assert(GDT_USER_CODE == GDT_USER_DATA + 8, "SYSRET needs this order");

// The first entry has to be empty.
static const uint64_t gdt[] = {
    [INDEX(GDT_KERNEL_CODE)] = CODE_ENTRY,
    [INDEX(GDT_KERNEL_DATA)] = DATA_ENTRY,
    [INDEX(GDT_USER_DATA)] = DATA_ENTRY | USER,
    [INDEX(GDT_USER_CODE)] = CODE_ENTRY | USER,
};

// Tells the CPU where the table is. The CPU defines this layout.
struct gdt_pointer {
    uint16_t last_byte; // The table's size, minus 1.
    uint64_t address;
} __attribute__((packed));

// Implemented in gdt.asm
void gdt_load(const struct gdt_pointer *pointer, uint64_t code, uint64_t data);

void gdt_init(void)
{
    const struct gdt_pointer pointer = {
        .last_byte = sizeof(gdt) - 1,
        .address = (uint64_t)gdt,
    };

    gdt_load(&pointer, GDT_KERNEL_CODE, GDT_KERNEL_DATA);
}
