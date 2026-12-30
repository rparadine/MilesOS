/*
 * File: panic.h
 * Description: Stops the kernel with a clear message when something is badly wrong.
 *
 * Future features:
 *   - List the function calls that led to the problem
 *   - Stop the other CPU cores first
 *   - Save the message so that it can be read after a restart
 */

#ifndef MILESOS_PANIC_H
#define MILESOS_PANIC_H

#include "format.h"

struct interrupt_frame;

/*
 * Report the problem on the screen and serial port, then halt for good. Takes a
 * printf-style pattern. Works at any time, even before there is a screen.
 */
#define panic(...) panic_at(__FILE__ ":" PANIC_TEXT(__LINE__), __VA_ARGS__)

/*
 * Panic unless the condition holds. ASSERT is for debug builds: release builds
 * do not even evaluate it, so it must not have side effects. ASSERT_ALWAYS stays
 * in every build. Use it for quick checks, and where carrying on would do damage.
 */
#define ASSERT(condition)                                                                          \
    do {                                                                                           \
        if (CONFIG_DEBUG && !(condition)) {                                                        \
            panic("assertion failed: %s", #condition);                                             \
        }                                                                                          \
    } while (0)

#define ASSERT_ALWAYS(condition)                                                                   \
    do {                                                                                           \
        if (__builtin_expect(!(condition), 0)) {                                                   \
            panic("assertion failed: %s", #condition);                                             \
        }                                                                                          \
    } while (0)

// Two steps, so that __LINE__ becomes a number before it becomes text.
#define PANIC_TEXT(x)  PANIC_TEXT_(x)
#define PANIC_TEXT_(x) #x

// Use the macros above, which fill in 'where'.
_Noreturn void panic_at(const char *where, const char *pattern, ...) PRINTF_LIKE(2, 3);

// For a problem that the CPU reported. Shows what the CPU was doing at that moment.
_Noreturn void panic_interrupted(const struct interrupt_frame *frame, const char *pattern, ...)
    PRINTF_LIKE(2, 3);

#endif
