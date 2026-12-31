/*
 * File: backtrace.c
 * Description: Follows the frame pointers on the stack to find out who called whom.
 *
 * Every function starts by saving RBP, then makes RBP point to that saved value.
 * So each one leads to the function that called it, like a chain.
 *
 * Future features:
 *   - Show the names of the functions
 *   - List the calls of a program or another thread
 */

#include "backtrace.h"
#include "log.h"
#include "paging.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Leaves room on the screen for the rest of the report.
#define MAX_CALLS 16

// What RBP points to.
struct stack_frame {
    uint64_t caller; // The RBP of the function that made the call.
    uint64_t return_address;
};

static bool is_readable(uint64_t address)
{
    // Both halves are checked, because the frame could cross into the next page.
    return address % 8 == 0 && paging_is_mapped(address) &&
           paging_is_mapped(address + offsetof(struct stack_frame, return_address));
}

void backtrace_print(uint64_t frame_pointer)
{
    for (size_t i = 0; is_readable(frame_pointer); i++) {
        const struct stack_frame *frame = (const struct stack_frame *)frame_pointer;

        // The bootloader leaves a 0 here for the first function.
        if (!frame->return_address) {
            return;
        }
        if (i == MAX_CALLS) {
            kprintf(LOG_PANIC, "  and more");
            return;
        }
        if (i == 0) {
            kprintf(LOG_PANIC, "called from, latest first:");
        }
        kprintf(LOG_PANIC, "  %p", (void *)frame->return_address);

        // Stacks grow down, so a caller is always higher up. If not, this is damaged.
        if (frame->caller <= frame_pointer) {
            return;
        }
        frame_pointer = frame->caller;
    }
}
