/*
 * File: format.h
 * Description: Turns values into text, following a printf-style pattern.
 *
 * Supported: %c %s %d %i %u %x %X %p %%
 *   - Sizes: l, ll and z, as in %lu or %zu
 *   - Width: %8d pads with spaces, %08d with zeros, %-8d on the right
 *   - Cut short: %.8s prints at most 8 characters
 *   - A * takes the width or cut-off from the arguments, as in %*d
 *
 * %p always prints 0x and 16 digits, so that addresses line up.
 *
 * Future features:
 *   - Print a symbol name in place of an address
 *   - Print sizes in readable units such as MiB
 */

#ifndef MILESOS_FORMAT_H
#define MILESOS_FORMAT_H

#include <stdarg.h>
#include <stddef.h>

// Lets GCC check the arguments against the pattern.
#define PRINTF_LIKE(pattern, first_argument)                                                       \
    __attribute__((format(printf, pattern, first_argument)))

/*
 * Write at most 'size' bytes, always ending in a zero byte unless size is 0.
 * Returns the full length, so a return value of 'size' or more means the text
 * was cut short.
 */
int snprintf(char *to, size_t size, const char *pattern, ...) PRINTF_LIKE(3, 4);
int vsnprintf(char *to, size_t size, const char *pattern, va_list args) PRINTF_LIKE(3, 0);

// Pass each character to 'put' instead of storing it. Returns the length.
int format_to(void (*put)(void *context, char c), void *context, const char *pattern, va_list args)
    PRINTF_LIKE(3, 0);

#endif
