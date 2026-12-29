/*
 * File: panic.c
 * Description: Implements the last thing the kernel does when it cannot go on.
 *
 * Future features:
 *   - List the function calls that led to the problem
 *   - Show the CPU's registers
 *   - Stop the other CPU cores first
 *   - Save the message so that it can be read after a restart
 */

#include "panic.h"

#include "console.h"
#include "cpu.h"
#include "log.h"
#include "serial.h"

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

_Noreturn void panic_at(const char *where, const char *pattern, ...)
{
    va_list args;

    cpu_disable_interrupts();

    // Counted before anything that could fail, so this can never go on forever.
    started++;
    if (started == 1) {
        first_where = where;
        first_pattern = pattern;

        // The problem may have struck in the middle of a line.
        serial_write_char('\n');
        console_write_char('\n');
        va_start(args, pattern);
        vkprintf(LOG_PANIC, pattern, args);
        va_end(args);
        kprintf(LOG_PANIC, "at %s", where);
        kprintf(LOG_PANIC, "MilesOS has stopped. Restart the computer to continue.");
    } else if (started == 2) {
        // The serial port first, because it is the simpler of the two.
        report_plainly(serial_write, where, pattern);
        report_plainly(console_write, where, pattern);
    }
    cpu_halt_forever();
}
