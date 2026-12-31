/*
 * File: paging.h
 * Description: Looks up addresses in the page tables, which decide what memory can be used.
 *
 * Future features:
 *   - Map, unmap and protect memory
 *   - Replace the bootloader's page tables
 */

#ifndef MILESOS_PAGING_H
#define MILESOS_PAGING_H

#include <stdbool.h>
#include <stdint.h>

// Whether the kernel can read this address. Always false for user addresses, and before boot_init.
bool paging_is_mapped(uint64_t address);

#endif
