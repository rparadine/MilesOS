/*
 * File: symbols.c
 * Description: Looks up function names in the list that tools/symbols.c makes from the kernel file.
 *
 * Future features:
 *   - Show source file names and line numbers
 */

#include "symbols.h"

#include <stddef.h>
#include <stdint.h>

const char *symbols_find(uint64_t address, uint64_t *offset)
{
    if (address < symbol_table[0].address) {
        return NULL;
    }
    // Slow but simple, which is best for something that runs when the kernel is broken.
    for (const struct symbol *symbol = symbol_table; symbol->name; symbol++) {
        if (address < symbol[1].address) {
            *offset = address - symbol->address;
            return symbol->name;
        }
    }
    return NULL;
}
