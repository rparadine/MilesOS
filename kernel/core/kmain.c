/*
 * File: kmain.c
 * Description: Serves as the kernel's entry point and starts each part of the kernel in order.
 *
 * Future features:
 *   - Set up timers and memory management
 *   - Start the scheduler and the other CPU cores
 *   - Launch the first user program
 */

#include "acpi.h"
#include "boot.h"
#include "cpu.h"
#include "cpu_features.h"
#include "interrupt.h"
#include "log.h"
#include "madt.h"
#include "panic.h"
#include "serial.h"
#include "string.h"

// Limine jumps here in 64-bit mode with paging on.
_Noreturn void kmain(void);

_Noreturn void kmain(void)
{
    // First, so that everything after it can report problems.
    if (serial_init()) {
        kprintf(LOG_DEBUG, "serial port is ready");
    }
    cpu_init();
    interrupt_init();
    cpu_features_init();

    // From here on, messages appear on the screen too.
    boot_init();
    if (has_word(boot_info.cmdline, "verbose")) {
        log_show_debug();
    }
    kprintf(LOG_INFO, "MilesOS is starting");
    boot_log();
    cpu_features_log();
    if (!cpu_features_check()) {
        kprintf(LOG_ERROR, "MilesOS has stopped, because it cannot run on this PC");
        cpu_halt_forever();
    }
    cpu_protect_memory();
    acpi_init();
    madt_init();

    // A way to see what a panic looks like, chosen from the boot menu.
    if (has_word(boot_info.cmdline, "test-panic")) {
        panic("this is only a test");
    }
    // The same for a CPU exception.
    if (has_word(boot_info.cmdline, "test-exception")) {
        interrupt_test();
    }

    kprintf(LOG_INFO, "nothing left to do, halting");
    cpu_halt_forever();
}
