/*
 * File: paging.c
 * Description: Reads the page tables the same way the CPU does.
 *
 * Future features:
 *   - Map, unmap and protect memory
 *   - Replace the bootloader's page tables
 */

#include "paging.h"
#include "boot.h"
#include "cpu.h"

// Bits of a table entry. See the Intel SDM Volume 3A, "4-Level Paging".
#define PRESENT       (1ULL << 0)
#define LARGE_PAGE    (1ULL << 7)
#define PHYSICAL_MASK 0x000FFFFFFFFFF000

#define KERNEL_START 0xFFFF800000000000

#define PAGE_SHIFT       12
#define BITS_PER_LEVEL   9
#define ENTRIES          (1 << BITS_PER_LEVEL)
#define TOP_LEVEL_SHIFT  39 // Each entry in the top table covers 512 GiB.
#define LARGE_PAGE_SHIFT 30 // Large pages are 1 GiB or 2 MiB, never bigger.

bool paging_is_mapped(uint64_t address)
{
    uint64_t table = cpu_page_table() & PHYSICAL_MASK;

    if (address < KERNEL_START || !boot_info.direct_map) {
        return false;
    }
    for (int shift = TOP_LEVEL_SHIFT; shift >= PAGE_SHIFT; shift -= BITS_PER_LEVEL) {
        const uint64_t *entries = (const uint64_t *)(table + boot_info.direct_map);
        uint64_t entry = entries[(address >> shift) % ENTRIES];

        if (!(entry & PRESENT)) {
            return false;
        }
        if (shift <= LARGE_PAGE_SHIFT && (entry & LARGE_PAGE)) {
            return true;
        }
        table = entry & PHYSICAL_MASK;
    }
    return true;
}
