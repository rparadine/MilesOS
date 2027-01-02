/*
 * File: acpi.c
 * Description: Tests the search for ACPI tables with made-up firmware, most of it broken.
 *
 * Future features:
 *   - Test what is read from each kind of table
 */

#include "test.h"

#include "../../kernel/include/acpi.h"
#include "../../kernel/include/boot.h"

#include <string.h>

void k_acpi_init(void);
const struct acpi_table *k_acpi_find(const char *signature);

#define MEMORY_SIZE 0x10000
#define PAGE        0x1000

// Where things are in the made-up memory. Nothing is aligned, to be difficult.
#define RSDP  0x1003
#define XSDT  0x2005
#define RSDT  0x3007
#define MADT  0x4FF1 // Continues on the next page.
#define FADT  0x6001
#define OTHER 0x7001

struct boot_info k_boot_info;

// The page in front is what an address reaches if it is so high that it wraps around.
static _Alignas(PAGE) uint8_t with_page_in_front[PAGE + MEMORY_SIZE];
static uint8_t *const memory = with_page_in_front + PAGE;
static uint64_t missing_page; // 0 if all of the memory is there.

bool firmware_is_mapped(uint64_t address)
{
    uint64_t phys = address - (uint64_t)memory;

    if (address >= (uint64_t)with_page_in_front && address < (uint64_t)memory) {
        return true;
    }
    return address >= (uint64_t)memory && phys < MEMORY_SIZE &&
           (!missing_page || phys / PAGE != missing_page / PAGE);
}

static void put(uint64_t phys, uint64_t value, size_t size)
{
    memcpy(memory + phys, &value, size);
}

// Change one byte, so that all of them add up to 0.
static void fix_checksum(uint64_t phys, size_t size, size_t checksum_at)
{
    uint8_t sum = 0;

    memory[phys + checksum_at] = 0;
    for (size_t i = 0; i < size; i++) {
        sum += memory[phys + i];
    }
    memory[phys + checksum_at] = -sum;
}

static void make_table(uint64_t phys, const char *signature, uint32_t length)
{
    memcpy(memory + phys, signature, 4);
    put(phys + 4, length, 4);
    fix_checksum(phys, length, 9);
}

static void make_rsdp(uint8_t revision, uint32_t rsdt, uint64_t xsdt)
{
    memcpy(memory + RSDP, "RSD PTR ", 8);
    memory[RSDP + 15] = revision;
    put(RSDP + 16, rsdt, 4);
    put(RSDP + 20, 36, 4);
    put(RSDP + 24, xsdt, 8);
    fix_checksum(RSDP, 20, 8);
    fix_checksum(RSDP, 36, 32);
}

// Working firmware. The RSDT leaves out the FADT, to show which list was used.
static void reset(void)
{
    memset(with_page_in_front, 0, sizeof(with_page_in_front));
    missing_page = 0;
    k_boot_info.direct_map = (uint64_t)memory;
    k_boot_info.kernel_virt = 0xFFFFFFFF80000000;
    k_boot_info.rsdp_phys = RSDP;

    make_table(MADT, "APIC", 100);
    make_table(FADT, "FACP", 244);
    put(XSDT + 36, MADT, 8);
    put(XSDT + 44, FADT, 8);
    make_table(XSDT, "XSDT", 52);
    put(RSDT + 36, MADT, 4);
    make_table(RSDT, "RSDT", 40);
    make_rsdp(2, RSDT, XSDT);
}

static void start(void)
{
    clear_printed();
    k_acpi_init();
}

void make_firmware_with_madt(const uint8_t *data, size_t size)
{
    reset();
    memcpy(memory + MADT + 36, data, size);
    make_table(MADT, "APIC", 36 + size);
    start();
}

static bool found(const char *signature, uint64_t phys)
{
    return k_acpi_find(signature) == (const void *)(memory + phys);
}

static bool used_xsdt(void)
{
    start();
    return found("APIC", MADT) && found("FACP", FADT);
}

static bool used_rsdt(void)
{
    start();
    return found("APIC", MADT) && !k_acpi_find("FACP");
}

static bool found_nothing(const char *message)
{
    start();
    return !k_acpi_find("APIC") && !k_acpi_find("FACP") && strstr(printed, message);
}

// Whether only the MADT was left out, for this reason.
static bool left_out(const char *reason)
{
    char message[96];

    snprintf(message, sizeof(message), "[warn]  ignoring the ACPI table at 0x4ff1: %s\n", reason);
    start();
    return !k_acpi_find("APIC") && found("FACP", FADT) && strstr(printed, message) &&
           strstr(printed, "[info]  found 1 ACPI tables\n");
}

static void test_rsdp(void)
{
    reset();
    k_boot_info.rsdp_phys = 0;
    CHECK(found_nothing("[warn]  the firmware has no ACPI tables\n"));

    k_boot_info.rsdp_phys = MEMORY_SIZE;
    CHECK(found_nothing("is damaged"));
    k_boot_info.rsdp_phys = UINT64_MAX - 4;
    CHECK(found_nothing("is damaged"));
    reset();
    missing_page = RSDP;
    CHECK(found_nothing("is damaged"));
    reset();
    memory[RSDP + 9]++;
    CHECK(found_nothing("is damaged"));
    reset();
    memory[RSDP] = 'X';
    fix_checksum(RSDP, 20, 8);
    fix_checksum(RSDP, 36, 32);
    CHECK(found_nothing("is damaged"));

    // Revision 0 has no XSDT. What looks like its address is something else.
    reset();
    make_rsdp(0, RSDT, XSDT);
    CHECK(used_rsdt());

    // The newer part is damaged, but the older part is fine.
    reset();
    memory[RSDP + 33]++;
    CHECK(used_rsdt());
    CHECK(strstr(printed, "[warn]  the address of the ACPI XSDT is damaged\n"));
    reset();
    put(RSDP + 20, 20, 4);
    fix_checksum(RSDP, 20, 32);
    CHECK(used_rsdt());
    reset();
    put(RSDP + 20, UINT32_MAX, 4);
    CHECK(used_rsdt());
}

static void test_root(void)
{
    reset();
    make_rsdp(2, RSDT, 0);
    CHECK(used_rsdt());
    CHECK(!strstr(printed, "[warn]"));
    reset();
    make_rsdp(2, RSDT, UINT64_MAX - 8);
    CHECK(used_rsdt());
    reset();
    memory[XSDT + 20]++;
    CHECK(used_rsdt());
    reset();
    make_table(XSDT, "RSDT", 52);
    CHECK(used_rsdt());
    CHECK(strstr(printed, "it is not the XSDT\n"));

    // Without an RSDT, there is nothing left to try.
    reset();
    make_rsdp(2, 0, 0);
    CHECK(found_nothing("[warn]  the list of ACPI tables is missing or damaged\n"));
    reset();
    make_rsdp(0, MEMORY_SIZE, 0);
    CHECK(found_nothing("is missing or damaged"));

    // Empty places are skipped, and so is half an address at the end.
    reset();
    put(XSDT + 36, 0, 8);
    put(XSDT + 52, OTHER, 4);
    make_table(XSDT, "XSDT", 56);
    start();
    CHECK(!k_acpi_find("APIC") && found("FACP", FADT));
    CHECK(!strstr(printed, "[warn]"));

    // An empty list is odd, but allowed.
    reset();
    make_table(XSDT, "XSDT", 36);
    CHECK(found_nothing("[info]  found 0 ACPI tables\n"));
}

static void test_tables(void)
{
    reset();
    CHECK(used_xsdt());
    CHECK(strstr(printed, "[info]  found 2 ACPI tables\n"));
    CHECK(!strstr(printed, "[warn]"));
    CHECK(!k_acpi_find("XSDT"));
    CHECK(!k_acpi_find("HPET"));

    memory[MADT + 50]++;
    CHECK(left_out("its checksum is wrong"));
    reset();
    make_table(MADT, "APIC", 35);
    CHECK(left_out("its length is impossible"));
    reset();
    put(MADT + 4, UINT32_MAX, 4);
    CHECK(left_out("its length is impossible"));
    reset();
    put(MADT + 4, MEMORY_SIZE, 4);
    CHECK(left_out("part of it is not in memory"));
    reset();
    missing_page = MADT + 36;
    CHECK(left_out("it is not in memory"));
    // Here only the end of the table is on the missing page.
    reset();
    make_table(MADT, "APIC", PAGE + 100);
    put(XSDT + 44, OTHER + PAGE, 8);
    make_table(OTHER + PAGE, "FACP", 244);
    make_table(XSDT, "XSDT", 52);
    missing_page = MADT + PAGE + 99;
    start();
    CHECK(!k_acpi_find("APIC") && found("FACP", OTHER + PAGE));
    CHECK(strstr(printed, "part of it is not in memory"));

    // Good tables, but at addresses that no memory can have. The first is where the kernel is.
    reset();
    k_boot_info.kernel_virt = (uint64_t)memory + OTHER;
    make_table(OTHER, "APIC", 40);
    put(XSDT + 36, OTHER, 8);
    make_table(XSDT, "XSDT", 52);
    start();
    CHECK(!k_acpi_find("APIC") && found("FACP", FADT));
    CHECK(strstr(printed, "it is not in memory"));
    // This one starts just before address 0, and continues after it.
    reset();
    make_table(-16ULL, "APIC", 40);
    put(XSDT + 36, -16ULL, 8);
    make_table(XSDT, "XSDT", 52);
    start();
    CHECK(!k_acpi_find("APIC") && found("FACP", FADT));
    CHECK(strstr(printed, "it is not in memory"));

    // The first of two tables with the same name. An odd name is printed safely.
    reset();
    make_table(FADT, "APIC", 40);
    CHECK(used_rsdt());
    make_table(FADT, "A\x1B\n\xFF", 40);
    start();
    CHECK(strstr(printed, "0x000000006001         40 bytes  A???\n"));

    // There is room for 128 tables, so the one after that is left out.
    reset();
    for (size_t i = 0; i < 128; i++) {
        put(XSDT + 36 + i * 8, FADT, 8);
    }
    put(XSDT + 36 + 128 * 8, MADT, 8);
    make_table(XSDT, "XSDT", 36 + 129 * 8);
    start();
    CHECK(!k_acpi_find("APIC") && found("FACP", FADT));
}

void test_acpi(void)
{
    test_tables();
    test_root();
    test_rsdp();
    clear_printed();
}
