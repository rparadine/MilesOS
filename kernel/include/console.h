/*
 * File: console.h
 * Description: Shows text on the screen, scrolling when it is full.
 *
 * Future features:
 *   - Show a cursor where typed text will appear
 *   - Understand the color and cursor codes that terminal programs send
 *   - Several consoles to switch between
 *   - Scroll back to earlier text
 */

#ifndef MILESOS_CONSOLE_H
#define MILESOS_CONSOLE_H

#include "boot.h"

enum console_color {
    CONSOLE_BLACK,
    CONSOLE_RED,
    CONSOLE_GREEN,
    CONSOLE_YELLOW,
    CONSOLE_BLUE,
    CONSOLE_MAGENTA,
    CONSOLE_CYAN,
    CONSOLE_WHITE,
    CONSOLE_GRAY,
    CONSOLE_BRIGHT_RED,
    CONSOLE_BRIGHT_GREEN,
    CONSOLE_BRIGHT_YELLOW,
    CONSOLE_BRIGHT_BLUE,
    CONSOLE_BRIGHT_MAGENTA,
    CONSOLE_BRIGHT_CYAN,
    CONSOLE_BRIGHT_WHITE,
};

/*
 * Clear the screen and start at the top left. 'pixels' is where the screen's
 * memory can be reached. Returns false if the screen cannot be used, and then
 * the functions below do nothing.
 */
bool console_init(const struct boot_framebuffer *layout, void *pixels);

// Applies to text written from now on.
void console_set_color(enum console_color text, enum console_color background);

// Also handles \n, \r, \t and \b. Anything the console cannot show becomes a "?".
void console_write_char(char c);
void console_write(const char *text);

#endif
