/*
 * File: io.h
 * Description: Reads and writes x86 I/O ports, which older devices use instead of memory.
 *
 * Future features:
 *   - Read and write 16-bit and 32-bit ports
 */

#ifndef MILESOS_IO_H
#define MILESOS_IO_H

#include <stdint.h>

static inline void io_write8(uint16_t port, uint8_t value)
{
    __asm__ volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

static inline uint8_t io_read8(uint16_t port)
{
    uint8_t value;

    __asm__ volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

#endif
