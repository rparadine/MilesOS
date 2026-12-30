/*
 * File: interrupt.c
 * Description: Builds the interrupt table (IDT) and decides what to do about each exception.
 *
 * Future features:
 *   - Let drivers handle interrupts from their devices
 *   - Stop only the program that caused an exception, not the whole system
 */

#include "interrupt.h"
#include "cpu.h"
#include "gdt.h"
#include "log.h"
#include "panic.h"

#include <stddef.h>
#include <stdint.h>

#define INTERRUPT_COUNT 256
#define EXCEPTION_COUNT 32 // The CPU keeps the first 32 for itself.

#define VECTOR_NMI           2
#define VECTOR_DOUBLE_FAULT  8
#define VECTOR_PAGE_FAULT    14
#define VECTOR_MACHINE_CHECK 18

// Bits of a page fault's error code. See the Intel SDM Volume 3A, "Page-Fault Exceptions".
#define PAGE_FAULT_MAPPED    (1 << 0) // The page exists, but may not be used this way.
#define PAGE_FAULT_WRITE     (1 << 1)
#define PAGE_FAULT_USER      (1 << 2)
#define PAGE_FAULT_BAD_ENTRY (1 << 3) // The page table itself is wrong.
#define PAGE_FAULT_RUN       (1 << 4)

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

/*
 * See the Intel SDM Volume 3A, "Exception and Interrupt Vectors", and the AMD
 * manual Volume 2 for 28 to 30. The numbers left out are reserved.
 */
static const char *const exception_names[EXCEPTION_COUNT] = {
    [0] = "divide error",
    [1] = "debug exception",
    [VECTOR_NMI] = "non-maskable interrupt",
    [3] = "breakpoint",
    [4] = "overflow",
    [5] = "bound range exceeded",
    [6] = "invalid opcode",
    [7] = "floating point not available",
    [VECTOR_DOUBLE_FAULT] = "double fault",
    [9] = "coprocessor segment overrun",
    [10] = "invalid task state segment",
    [11] = "segment not present",
    [12] = "stack segment fault",
    [13] = "general protection fault",
    [VECTOR_PAGE_FAULT] = "page fault",
    [16] = "x87 floating point error",
    [17] = "alignment check",
    [VECTOR_MACHINE_CHECK] = "machine check",
    [19] = "SIMD floating point error",
    [20] = "virtualization exception",
    [21] = "control protection exception",
    [28] = "hypervisor injection exception",
    [29] = "VMM communication exception",
    [30] = "security exception",
};

static void explain_page_fault(uint64_t error_code)
{
    const char *who = error_code & PAGE_FAULT_USER ? "a user program" : "the kernel";
    const char *action = "read from";
    const char *reason = "it is not mapped";

    if (error_code & PAGE_FAULT_RUN) {
        action = "run code at";
    } else if (error_code & PAGE_FAULT_WRITE) {
        action = "write to";
    }
    if (error_code & PAGE_FAULT_BAD_ENTRY) {
        reason = "its page table entry is invalid";
    } else if (error_code & PAGE_FAULT_MAPPED) {
        reason = "that is not allowed";
    }
    kprintf(LOG_PANIC, "%s tried to %s 0x%lx, but %s", who, action, cpu_page_fault_address(),
            reason);
}

void interrupt_print_details(const struct interrupt_frame *frame)
{
    if (frame->vector == VECTOR_PAGE_FAULT) {
        explain_page_fault(frame->error_code);
    }

    // Three to a line, so that it fits on a screen of 80 columns.
    kprintf(LOG_PANIC, "rax %016lx  rbx %016lx  rcx %016lx", frame->rax, frame->rbx, frame->rcx);
    kprintf(LOG_PANIC, "rdx %016lx  rsi %016lx  rdi %016lx", frame->rdx, frame->rsi, frame->rdi);
    kprintf(LOG_PANIC, "rbp %016lx  rsp %016lx  r8  %016lx", frame->rbp, frame->rsp, frame->r8);
    kprintf(LOG_PANIC, "r9  %016lx  r10 %016lx  r11 %016lx", frame->r9, frame->r10, frame->r11);
    kprintf(LOG_PANIC, "r12 %016lx  r13 %016lx  r14 %016lx", frame->r12, frame->r13, frame->r14);
    kprintf(LOG_PANIC, "r15 %016lx  rflags 0x%lx  cs 0x%lx  ss 0x%lx", frame->r15, frame->rflags,
            frame->cs, frame->ss);
}

void interrupt_handle(const struct interrupt_frame *frame)
{
    if (frame->vector >= EXCEPTION_COUNT) {
        panic_interrupted(frame, "unexpected interrupt %lu", frame->vector);
    }

    const char *name = exception_names[frame->vector];

    panic_interrupted(frame, "%s (CPU exception %lu), error code 0x%lx",
                      name ? name : "unknown problem", frame->vector, frame->error_code);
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
