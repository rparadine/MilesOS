/*
 * File: test.h
 * Description: Declares what the test files that run on Linux share.
 *
 * Future features:
 *   - Run only the tests that were asked for
 */

#ifndef MILESOS_TEST_H
#define MILESOS_TEST_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

extern int checks, failures;

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        checks++;                                                                                  \
        if (!(condition)) {                                                                        \
            failures++;                                                                            \
            printf("FAIL  %s:%d: %s\n", __FILE__, __LINE__, #condition);                           \
        }                                                                                          \
    } while (0)

void test_acpi(void);
void test_console(void);
void test_cpu_features(void);
void test_madt(void);
void test_panic(void);

// What the kernel sent to the stand-in serial port.
extern char printed[1024];
void clear_printed(void);

// If set, called before each character reaches the serial port.
extern void (*before_serial)(void);

// Whether an address is in the made-up memory that holds the ACPI tables.
bool firmware_is_mapped(uint64_t address);

// Start over with working tables, and with these bytes after the header of the MADT.
void make_firmware_with_madt(const uint8_t *data, size_t size);

#endif
