/*
 * File: panic.c
 * Description: Implements the last thing the kernel does when it cannot go on.
 *
 * Future features:
 *   - Stop the other CPU cores first
 *   - Save the message so that it can be read after a restart
 */

#include "panic.h"

#include "backtrace.h"
#include "console.h"
#include "cpu.h"
#include "interrupt.h"
#include "log.h"
#include "serial.h"
#include "symbols.h"

#include <stddef.h>
#include <stdint.h>

// How many panics have started
static int started;

// The first panic, which is the one that matters.
static const char *first_where, *first_pattern;

// Uses as little code as possible, so patterns are shown without being filled in.
static void report_plainly(void (*write)(const char *text), const char *where, const char *pattern)
{
    write("\n[panic] ");
    write(first_pattern);
    write("\n[panic] at ");
    write(first_where);
    write("\n[panic] reporting that failed: ");
    write(pattern);
    write("\n[panic] at ");
    write(where);
    write("\n");
}

static void print_location(uint64_t address)
{
    uint64_t offset;
    const char *name = symbols_find(address, &offset);

    if (name) {
        kprintf(LOG_PANIC, "in the code at %p, %s+0x%lx", (void *)address, name, offset);
    } else {
        kprintf(LOG_PANIC, "in the code at %p", (void *)address);
    }
}

/*
 * Takes either a frame, or the place in the source code that noticed the problem
 * and the frame pointer to list the calls from.
 */
static _Noreturn void stop(const struct interrupt_frame *frame, const char *where, uint64_t caller,
                           const char *pattern, va_list args)
{
    cpu_disable_interrupts();

    // Counted before anything that could fail, so this can never go on forever.
    started++;
    if (started == 1) {
        first_where = where;
        first_pattern = pattern;

        // The problem may have struck in the middle of a line.
        serial_write_char('\n');
        console_write_char('\n');
        vkprintf(LOG_PANIC, pattern, args);
        if (frame) {
            print_location(frame->rip);
            interrupt_print_details(frame);
            backtrace_print(frame->rbp);
        } else {
            kprintf(LOG_PANIC, "at %s", where);
            backtrace_print(caller);
        }
        kprintf(LOG_PANIC, "MilesOS has stopped. Restart the computer to continue.");
    } else if (started == 2) {
        // The serial port first, because it is the simpler of the two.
        report_plainly(serial_write, where, pattern);
        report_plainly(console_write, where, pattern);
    }
    cpu_halt_forever();
}

_Noreturn void panic_at(const char *where, const char *pattern, ...)
{
    va_list args;

    va_start(args, pattern);
    stop(NULL, where, (uint64_t)__builtin_frame_address(0), pattern, args);
}

_Noreturn void panic_interrupted(const struct interrupt_frame *frame, const char *pattern, ...)
{
    va_list args;

    va_start(args, pattern);
    stop(frame, "an address the CPU reported", 0, pattern, args);
}
