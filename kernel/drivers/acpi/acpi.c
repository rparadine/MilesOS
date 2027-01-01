/*
 * File: acpi.c
 * Description: Finds the ACPI tables in memory and checks them before anything uses them.
 *
 * The bootloader gives us the address of the RSDP. That leads to a root table, a
 * list with the addresses of all other tables. There are two kinds: the XSDT has
 * 64-bit addresses, and the older RSDT has 32-bit ones. See the ACPI Specification,
 * "ACPI Software Programming Model".
 *
 * Future features:
 *   - Read the interrupt controllers, CPU cores, timers and PCI details
 *   - Turn the PC off, and react to the power button
 */

#include "acpi.h"
#include "boot.h"
#include "log.h"
#include "paging.h"
#include "string.h"

#include <stdbool.h>
#include <stddef.h>

#define MAX_TABLES     128
#define MAX_TABLE_SIZE (16 * 1024 * 1024) // Far more than any real table needs.
#define PAGE_SIZE      4096ULL

#define RSDP_SIGNATURE "RSD PTR "

struct rsdp {
    char signature[8];
    uint8_t checksum; // Only covers the fields up to rsdt_phys.
    char oem_id[6];
    uint8_t revision;
    uint32_t rsdt_phys;

    // Only there from revision 2 on.
    uint32_t length;
    uint64_t xsdt_phys;
    uint8_t extended_checksum;
    uint8_t reserved[3];
} __attribute__((packed));

#define OLD_RSDP_SIZE offsetof(struct rsdp, length)

// Physical addresses, because Limine's mapping of memory goes away later.
static uint64_t tables[MAX_TABLES];
static size_t table_count;

static const void *to_virt(uint64_t phys)
{
    return (const void *)(phys + boot_info.direct_map);
}

// The firmware can give us any address, so make sure that reading there is safe.
static bool is_readable(uint64_t phys, uint64_t size)
{
    uint64_t end = phys + size;

    // The direct map ends before the kernel. Anything higher is not a physical address.
    if (end < phys || end > boot_info.kernel_virt - boot_info.direct_map) {
        return false;
    }
    for (uint64_t page = phys / PAGE_SIZE * PAGE_SIZE; page < end; page += PAGE_SIZE) {
        if (!paging_is_mapped(page + boot_info.direct_map)) {
            return false;
        }
    }
    return true;
}

static bool adds_up_to_zero(const void *data, size_t size)
{
    const uint8_t *bytes = data;
    uint8_t sum = 0;

    for (size_t i = 0; i < size; i++) {
        sum += bytes[i];
    }
    return sum == 0;
}

// What is wrong with a table, or NULL if it can be used.
static const char *find_problem(uint64_t phys)
{
    const struct acpi_table *table = to_virt(phys);

    if (!is_readable(phys, sizeof(*table))) {
        return "it is not in memory";
    }
    if (table->length < sizeof(*table) || table->length > MAX_TABLE_SIZE) {
        return "its length is impossible";
    }
    if (!is_readable(phys, table->length)) {
        return "part of it is not in memory";
    }
    if (!adds_up_to_zero(table, table->length)) {
        return "its checksum is wrong";
    }
    return NULL;
}

static bool check_table(uint64_t phys)
{
    const char *problem = find_problem(phys);

    if (problem) {
        kprintf(LOG_WARN, "ignoring the ACPI table at 0x%lx: %s", phys, problem);
    }
    return !problem;
}

static bool has_signature(const struct acpi_table *table, const char *signature)
{
    return strncmp(table->signature, signature, sizeof(table->signature)) == 0;
}

static void add_table(uint64_t phys)
{
    const struct acpi_table *table = to_virt(phys);
    char name[sizeof(table->signature) + 1] = "";

    if (!check_table(phys)) {
        return;
    }
    if (table_count == MAX_TABLES) {
        kprintf(LOG_WARN, "ignoring the ACPI table at 0x%lx: there are too many", phys);
        return;
    }
    tables[table_count++] = phys;

    // A correct checksum does not mean that the name can be printed.
    for (size_t i = 0; i < sizeof(table->signature); i++) {
        char c = table->signature[i];

        name[i] = c >= ' ' && c <= '~' ? c : '?';
    }
    kprintf(LOG_DEBUG, "  0x%012lx %10u bytes  %s", phys, table->length, name);
}

// Returns false if the root table itself cannot be used.
static bool read_root(uint64_t phys, const char *signature, size_t address_size)
{
    const struct acpi_table *root = to_virt(phys);

    // Some firmware leaves out one of the two root tables.
    if (!phys || !check_table(phys)) {
        return false;
    }
    if (!has_signature(root, signature)) {
        kprintf(LOG_WARN, "ignoring the ACPI table at 0x%lx: it is not the %s", phys, signature);
        return false;
    }

    kprintf(LOG_DEBUG, "ACPI tables, from the %s:", signature);
    for (size_t at = sizeof(*root); at + address_size <= root->length; at += address_size) {
        uint64_t address = 0;

        // Copied, because the addresses in an XSDT are not aligned.
        memcpy(&address, (const uint8_t *)root + at, address_size);
        // Some firmware leaves places in the list empty.
        if (address) {
            add_table(address);
        }
    }
    return true;
}

static const struct rsdp *find_rsdp(void)
{
    const struct rsdp *rsdp = to_virt(boot_info.rsdp_phys);

    if (!boot_info.rsdp_phys) {
        kprintf(LOG_WARN, "the firmware has no ACPI tables");
        return NULL;
    }
    if (!is_readable(boot_info.rsdp_phys, OLD_RSDP_SIZE) ||
        memcmp(rsdp->signature, RSDP_SIGNATURE, sizeof(rsdp->signature)) != 0 ||
        !adds_up_to_zero(rsdp, OLD_RSDP_SIZE)) {
        kprintf(LOG_WARN, "the start of the ACPI tables, at 0x%lx, is damaged",
                boot_info.rsdp_phys);
        return NULL;
    }
    return rsdp;
}

// 0 if there is no XSDT, or if the part of the RSDP that leads to it is damaged.
static uint64_t find_xsdt(const struct rsdp *rsdp)
{
    if (rsdp->revision < 2) {
        return 0;
    }
    if (!is_readable(boot_info.rsdp_phys, sizeof(*rsdp)) || rsdp->length < sizeof(*rsdp) ||
        rsdp->length > PAGE_SIZE || !is_readable(boot_info.rsdp_phys, rsdp->length) ||
        !adds_up_to_zero(rsdp, rsdp->length)) {
        kprintf(LOG_WARN, "the address of the ACPI XSDT is damaged");
        return 0;
    }
    return rsdp->xsdt_phys;
}

void acpi_init(void)
{
    const struct rsdp *rsdp = find_rsdp();

    table_count = 0;
    if (!rsdp) {
        return;
    }
    if (!read_root(find_xsdt(rsdp), "XSDT", sizeof(uint64_t)) &&
        !read_root(rsdp->rsdt_phys, "RSDT", sizeof(uint32_t))) {
        kprintf(LOG_WARN, "the list of ACPI tables is missing or damaged");
        return;
    }
    kprintf(LOG_INFO, "found %zu ACPI tables", table_count);
}

const struct acpi_table *acpi_find(const char *signature)
{
    for (size_t i = 0; i < table_count; i++) {
        const struct acpi_table *table = to_virt(tables[i]);

        if (has_signature(table, signature)) {
            return table;
        }
    }
    return NULL;
}
