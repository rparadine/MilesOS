/*
 * File: symbols.h
 * Description: Finds out which kernel function an address belongs to.
 *
 * Future features:
 *   - Show source file names and line numbers
 */

#ifndef MILESOS_SYMBOLS_H
#define MILESOS_SYMBOLS_H

#include <stdint.h>

struct symbol {
    uint64_t address;
    const char *name;
};

// Every kernel function, lowest address first. The last entry has no name and marks the end.
extern const struct symbol symbol_table[];

/*
 * The name of the function that contains the address, or NULL if there is none.
 * 'offset' is set to how far into the function the address is.
 */
const char *symbols_find(uint64_t address, uint64_t *offset);

#endif
