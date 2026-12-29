/*
 * File: log.h
 * Description: Prints kernel messages on the screen and serial port, each with a level of
 * seriousness.
 *
 * Future features:
 *   - Add the time and CPU to each message
 *   - Keep recent messages in memory so programs can read them
 */

#ifndef MILESOS_LOG_H
#define MILESOS_LOG_H

#include "format.h"

enum log_level {
    LOG_DEBUG, // only shown in debug builds, or after log_show_debug()
    LOG_INFO,
    LOG_WARN,
    LOG_ERROR,
    LOG_PANIC, // only for panic()
};

// Show debug messages from now on, even in a release build.
void log_show_debug(void);

// Prints one line, with the level in front and the line ending added.
void kprintf(enum log_level level, const char *pattern, ...) PRINTF_LIKE(2, 3);
void vkprintf(enum log_level level, const char *pattern, va_list args) PRINTF_LIKE(2, 0);

#endif
