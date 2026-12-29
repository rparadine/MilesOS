/*
 * File: gdt.c
 * Description: Builds the segment table (GDT) and the task state segment (TSS), and makes the
 *              CPU use them.
 *
 * In 64-bit mode, segments no longer divide up memory. The CPU ignores their
 * start and size, so those are left at 0. What remains is whether code runs as
 * the kernel or as a user program, and that it is 64-bit.
 *
 * The TSS no longer has much to do with tasks. It is where the CPU looks up which
 * stack to switch to. Unlike the other segments, it does need a start and size.
 *
 * Future features:
 *   - Choose the stack to use when a user program enters the kernel
 *   - Catch faults that overflow their own stack
 */

#include "gdt.h"
#include "cpu.h"
#include "string.h"

#include <stddef.h>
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
#define TASK_STATE (9ULL << 40)     // A TSS that is not in use yet. For special system entries.

#define CODE_ENTRY (PRESENT | CODE_DATA | EXECUTABLE | READABLE | ACCESSED | CODE_64BIT)
#define DATA_ENTRY (PRESENT | CODE_DATA | WRITABLE | ACCESSED)

// Turns a segment register value into a position in the array.
#define INDEX(selector) ((selector) / 8)

_Static_assert(GDT_KERNEL_DATA == GDT_KERNEL_CODE + 8, "SYSCALL needs this order");
_Static_assert(GDT_USER_CODE == GDT_USER_DATA + 8, "SYSRET needs this order");

// What every core's table starts as. The first entry has to be empty.
static const uint64_t gdt_template[GDT_ENTRY_COUNT] = {
    [INDEX(GDT_KERNEL_CODE)] = CODE_ENTRY,
    [INDEX(GDT_KERNEL_DATA)] = DATA_ENTRY,
    [INDEX(GDT_USER_DATA)] = DATA_ENTRY | USER,
    [INDEX(GDT_USER_CODE)] = CODE_ENTRY | USER,
    // Filled in by add_task_state. It is twice as long, to fit a 64-bit address.
    [INDEX(GDT_TASK_STATE)] = 0,
    [INDEX(GDT_TASK_STATE) + 1] = 0,
};

// Tells the CPU where the table is. The CPU defines this layout.
struct gdt_pointer {
    uint16_t last_byte; // The table's size, minus 1.
    uint64_t address;
} __attribute__((packed));

// Implemented in gdt.asm
void gdt_load(const struct gdt_pointer *pointer, uint64_t code, uint64_t data);
void gdt_load_task_state(uint64_t selector);

static void add_task_state(struct cpu *cpu)
{
    struct task_state *state = &cpu->task_state;
    uint64_t address = (uint64_t)state;
    uint64_t last_byte = sizeof(*state) - 1;

    // Stacks grow down, so each one starts at its end.
    for (size_t i = 0; i < FAULT_STACK_COUNT; i++) {
        state->fault_stacks[i] = (uint64_t)cpu->fault_stacks[i] + FAULT_STACK_SIZE;
    }
    // Past the end means there is no list, so programs may not use any port.
    state->port_permissions = sizeof(*state);

    // The CPU wants the address in three pieces.
    uint64_t address_low = (address & 0xFFFFFF) << 16;
    uint64_t address_middle = ((address >> 24) & 0xFF) << 56;
    uint64_t address_high = address >> 32;

    cpu->gdt[INDEX(GDT_TASK_STATE)] =
        PRESENT | TASK_STATE | address_middle | address_low | last_byte;
    cpu->gdt[INDEX(GDT_TASK_STATE) + 1] = address_high;
}

void gdt_init(struct cpu *cpu)
{
    memcpy(cpu->gdt, gdt_template, sizeof(cpu->gdt));
    add_task_state(cpu);

    const struct gdt_pointer pointer = {
        .last_byte = sizeof(cpu->gdt) - 1,
        .address = (uint64_t)cpu->gdt,
    };

    gdt_load(&pointer, GDT_KERNEL_CODE, GDT_KERNEL_DATA);
    gdt_load_task_state(GDT_TASK_STATE);
}
