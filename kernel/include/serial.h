/*
 * File: serial.h
 * Description: Sends text out of the first serial port, COM1, for debugging.
 *
 * Future features:
 *   - Receive typed input, for a debug console over serial
 *   - Safe use from several CPU cores at once
 */

#ifndef MILESOS_SERIAL_H
#define MILESOS_SERIAL_H

#include <stdbool.h>

/*
 * Set up COM1 at 115200 baud, 8 data bits, no parity, 1 stop bit.
 * Returns false if there is no working port. Writing is then harmless and
 * does nothing, so callers do not need to check.
 */
bool serial_init(void);

void serial_write_char(char c);

// Each \n is sent as \r\n, which terminals expect.
void serial_write(const char *text);

#endif
