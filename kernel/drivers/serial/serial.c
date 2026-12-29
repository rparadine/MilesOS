/*
 * File: serial.c
 * Description: Driver for the 16550 serial port chip (UART) at COM1.
 *
 * Register layout: PC16550D datasheet (Texas Instruments), section 8.
 *
 * Future features:
 *   - Receive typed input using interrupts
 *   - Support other ports, including serial cards
 */

#include "serial.h"

#include "io.h"

#include <stdint.h>

#define COM1 0x3F8

// Registers, as offsets from the port's base address.
#define DATA          0         // Also the low divisor byte while LINE_DIVISOR is set
#define INTERRUPTS    1         // Also the high divisor byte while LINE_DIVISOR is set
#define FIFO_CONTROL  2
#define LINE_CONTROL  3
#define MODEM_CONTROL 4
#define LINE_STATUS   5

#define FIFO_ENABLE_AND_CLEAR 0x07

#define LINE_8N1     0x03
#define LINE_DIVISOR 0x80

#define MODEM_READY    0x03     // Tell the other end we are here (DTR and RTS)
#define MODEM_LOOPBACK 0x10     // Connect the transmitter to our own receiver

#define STATUS_RECEIVED    0x01
#define STATUS_CAN_SEND    0x20
#define STATUS_SENT_ALL    0x40
#define STATUS_NO_HARDWARE 0xFF // What an I/O port with nothing behind it reads as

// The chip divides 115200 by this to get the baud rate.
#define DIVISOR 1

/*
 * How many times to check for a status before giving up. One character takes
 * under 0.1 ms to send and a port read takes very roughly 1 us, so a working
 * port answers long before this.
 */
#define MAX_POLLS 100000

static bool working;

static bool wait_for(uint8_t status)
{
    for (int i = 0; i < MAX_POLLS; i++) {
        if (io_read8(COM1 + LINE_STATUS) & status) {
            return true;
        }
    }
    return false;
}

// Send a byte to ourselves and check that it comes back.
static bool loopback_test(void)
{
    const uint8_t sent = 0xAE;

    io_write8(COM1 + MODEM_CONTROL, MODEM_LOOPBACK);
    io_write8(COM1 + DATA, sent);
    return wait_for(STATUS_RECEIVED) && io_read8(COM1 + DATA) == sent;
}

bool serial_init(void)
{
    working = false;

    if (io_read8(COM1 + LINE_STATUS) == STATUS_NO_HARDWARE) {
        return false;
    }
    // Let anything the firmware was still sending finish.
    if (!wait_for(STATUS_SENT_ALL)) {
        return false;
    }

    io_write8(COM1 + INTERRUPTS, 0);
    io_write8(COM1 + LINE_CONTROL, LINE_DIVISOR);
    io_write8(COM1 + DATA, DIVISOR & 0xFF);
    io_write8(COM1 + INTERRUPTS, DIVISOR >> 8);
    io_write8(COM1 + LINE_CONTROL, LINE_8N1);
    io_write8(COM1 + FIFO_CONTROL, FIFO_ENABLE_AND_CLEAR);

    working = loopback_test();
    io_write8(COM1 + MODEM_CONTROL, MODEM_READY);
    return working;
}

static void send(char c)
{
    if (!working) {
        return;
    }
    if (!wait_for(STATUS_CAN_SEND)) {
        // Stop using a stuck port, or every later character would wait too.
        working = false;
        return;
    }
    io_write8(COM1 + DATA, (uint8_t)c);
}

void serial_write_char(char c)
{
    if (c == '\n') {
        send('\r');
    }
    send(c);
}

void serial_write(const char *text)
{
    for (; *text; text++) {
        serial_write_char(*text);
    }
}
