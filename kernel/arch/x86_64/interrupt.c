/*
 * File: interrupt.c
 * Description: Builds the interrupt table (IDT) and decides what to do about each exception.
 *
 * Future features:
 *   - Name each exception and show the CPU's registers
 *   - Let drivers handle interrupts from their devices
 *   - Stop only the program that caused an exception, not the whole system
 */

#include "interrupt.h"
#include "gdt.h"
#include "panic.h"

#include <stddef.h>
#include <stdint.h>

#define INTERRUPT_COUNT 256
#define EXCEPTION_COUNT 32 // The CPU keeps the first 32 for itself.

#define VECTOR_NMI           2
#define VECTOR_DOUBLE_FAULT  8
#define VECTOR_MACHINE_CHECK 18

// Present, only for the kernel, and no other interrupts until this one is handled.
#define INTERRUPT_GATE 0x8E

// One entry of the table. See the Intel SDM Volume 3A, "64-Bit Mode IDT".
struct interrupt_gate {
    uint16_t address_low;
    uint16_t code_segment;
    uint8_t fault_stack; // One of FAULT_STACK_*, or 0 to stay on the current stack.
    uint8_t type;
    uint16_t address_middle;
    uint32_t address_high;
    uint32_t reserved;
};

_Static_assert(sizeof(struct interrupt_gate) == 16, "the CPU defines this layout");

// interrupt.asm relies on these.
_Static_assert(offsetof(struct interrupt_frame, vector) == 15 * 8, "15 registers come first");
_Static_assert(offsetof(struct interrupt_frame, error_code) == 16 * 8, "then the vector");
_Static_assert(offsetof(struct interrupt_frame, rip) == 17 * 8, "then the error code");
_Static_assert(sizeof(struct interrupt_frame) == 22 * 8, "then 5 values from the CPU");

// Tells the CPU where the table is. The CPU defines this layout.
struct interrupt_table_pointer {
    uint16_t last_byte; // The table's size, minus 1.
    uint64_t address;
} __attribute__((packed));

// Every core can use the same table.
static struct interrupt_gate interrupt_table[INTERRUPT_COUNT];

// Implemented in interrupt.asm
extern const uint64_t interrupt_entry_points[INTERRUPT_COUNT];
void interrupt_load_table(const struct interrupt_table_pointer *pointer);

// Called from interrupt.asm
void interrupt_handle(const struct interrupt_frame *frame);

void interrupt_handle(const struct interrupt_frame *frame)
{
    const char *kind = frame->vector < EXCEPTION_COUNT ? "CPU exception" : "unexpected interrupt";

    panic("%s %lu, error code 0x%lx, in the code at %p", kind, frame->vector, frame->error_code,
          (void *)frame->rip);
}

static void add_gate(size_t vector)
{
    uint64_t address = interrupt_entry_points[vector];

    interrupt_table[vector] = (struct interrupt_gate){
        .address_low = (uint16_t)address,
        .code_segment = GDT_KERNEL_CODE,
        .type = INTERRUPT_GATE,
        .address_middle = (uint16_t)(address >> 16),
        .address_high = (uint32_t)(address >> 32),
    };
}

void interrupt_init(void)
{
    for (size_t i = 0; i < INTERRUPT_COUNT; i++) {
        add_gate(i);
    }
    interrupt_table[VECTOR_DOUBLE_FAULT].fault_stack = FAULT_STACK_DOUBLE_FAULT;
    interrupt_table[VECTOR_NMI].fault_stack = FAULT_STACK_NMI;
    interrupt_table[VECTOR_MACHINE_CHECK].fault_stack = FAULT_STACK_MACHINE_CHECK;

    const struct interrupt_table_pointer pointer = {
        .last_byte = sizeof(interrupt_table) - 1,
        .address = (uint64_t)interrupt_table,
    };

    interrupt_load_table(&pointer);
}
