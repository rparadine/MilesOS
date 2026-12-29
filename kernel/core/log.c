/*
 * File: log.c
 * Description: Implements the kernel messages declared in log.h.
 *
 * Future features:
 *   - Add the time and CPU to each message
 *   - Keep lines from different CPU cores from mixing
 */

#include "log.h"

#include "console.h"
#include "serial.h"

static enum log_level lowest_shown = CONFIG_DEBUG ? LOG_DEBUG : LOG_INFO;

static const char *const prefixes[] = {
    [LOG_DEBUG] = "[debug] ", [LOG_INFO] = "[info]  ",  [LOG_WARN] = "[warn]  ",
    [LOG_ERROR] = "[error] ", [LOG_PANIC] = "[panic] ",
};

static const enum console_color prefix_colors[] = {
    [LOG_DEBUG] = CONSOLE_GRAY,         [LOG_INFO] = CONSOLE_BRIGHT_GREEN,
    [LOG_WARN] = CONSOLE_BRIGHT_YELLOW, [LOG_ERROR] = CONSOLE_BRIGHT_RED,
    [LOG_PANIC] = CONSOLE_BRIGHT_WHITE,
};

void log_show_debug(void)
{
    lowest_shown = LOG_DEBUG;
}

static void put(void *context, char c)
{
    (void)context;
    serial_write_char(c);
    console_write_char(c);
}

void vkprintf(enum log_level level, const char *pattern, va_list args)
{
    if (level < lowest_shown) {
        return;
    }
    serial_write(prefixes[level]);
    console_set_color(prefix_colors[level], level == LOG_PANIC ? CONSOLE_RED : CONSOLE_BLACK);
    console_write(prefixes[level]);
    console_set_color(CONSOLE_WHITE, CONSOLE_BLACK);

    format_to(put, NULL, pattern, args);
    put(NULL, '\n');
}

void kprintf(enum log_level level, const char *pattern, ...)
{
    va_list args;

    va_start(args, pattern);
    vkprintf(level, pattern, args);
    va_end(args);
}
