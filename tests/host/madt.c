/*
 * File: madt.c
 * Description: Tests reading CPU cores and interrupt controllers from made-up ACPI tables.
 *
 * Future features:
 *   - Test non-maskable interrupts that arrive through an I/O APIC
 */

#include "test.h"

#include "../../kernel/include/madt.h"

#include <string.h>

extern struct boot_info k_boot_info;
extern struct madt k_madt;
void k_madt_init(void);

// The entries of the table, after the address of the local APICs and the flags.
static uint8_t table[4096];
static size_t size;

// Numbers in the table start with the lowest byte.
#define U16(n) (n) & 0xFF, (n) >> 8 & 0xFF
#define U32(n) U16(n), U16((uint32_t)(n) >> 16)

#define ADD(...) add((const uint8_t[]){__VA_ARGS__}, sizeof((const uint8_t[]){__VA_ARGS__}))

static void add(const uint8_t *bytes, size_t count)
{
    memcpy(table + size, bytes, count);
    size += count;
}

static void reset(uint32_t flags)
{
    size = 0;
    ADD(U32(0xFEE00000), U32(flags));
}

static void add_cpu(uint8_t acpi_id, uint8_t lapic_id, uint32_t flags)
{
    ADD(0, 8, acpi_id, lapic_id, U32(flags));
}

static void add_x2apic(uint32_t acpi_id, uint32_t lapic_id, uint32_t flags)
{
    ADD(9, 16, 0, 0, U32(lapic_id), U32(flags), U32(acpi_id));
}

// Read the table, with this many cores found by the bootloader.
static void start(size_t cpu_count)
{
    make_firmware_with_madt(table, size);
    k_boot_info.cpu_count = cpu_count;
    clear_printed();
    k_madt_init();
}

static bool is_cpu(size_t i, uint32_t acpi_id, uint32_t lapic_id, uint8_t nmi_pin, bool active_low)
{
    const struct madt_cpu *cpu = &k_madt.cpus[i];

    return i < k_madt.cpu_count && cpu->acpi_id == acpi_id && cpu->lapic_id == lapic_id &&
           cpu->nmi_pin == nmi_pin && cpu->nmi_active_low == active_low;
}

static bool is_irq(size_t i, uint32_t gsi, bool active_low, bool level_triggered)
{
    const struct madt_isa_irq *irq = &k_madt.isa_irqs[i];

    return irq->gsi == gsi && irq->active_low == active_low &&
           irq->level_triggered == level_triggered;
}

static void test_normal(void)
{
    reset(1);
    ADD(4, 6, 0xFF, U16(0), 1); // Before the cores on purpose.
    add_cpu(0, 0, 1);
    add_cpu(1, 2, 1);
    add_cpu(2, 4, 0); // Turned off
    add_cpu(3, 6, 2); // Could be added while the PC is on
    ADD(1, 12, 5, 0, U32(0xFEC00000), U32(0));
    ADD(1, 12, 6, 0, U32(0xFEC01000), U32(24));
    ADD(2, 10, 0, 0, U32(2), U16(0));
    ADD(2, 10, 0, 9, U32(9), U16(0xD));
    ADD(2, 10, 0, 10, U32(30), U16(0xF));
    ADD(2, 10, 0, 11, U32(11), U16(0x5)); // The same as normal, but written out.
    ADD(0x80, 5, 1, 2, 3);                // Made up by the manufacturer
    start(2);

    CHECK(k_madt.lapic_phys == 0xFEE00000);
    CHECK(k_madt.has_legacy_pics);
    CHECK(k_madt.cpu_count == 2);
    CHECK(is_cpu(0, 0, 0, 1, false));
    CHECK(is_cpu(1, 1, 2, 1, false));
    CHECK(k_madt.io_apic_count == 2);
    CHECK(k_madt.io_apics[0].id == 5 && k_madt.io_apics[0].phys == 0xFEC00000);
    CHECK(k_madt.io_apics[0].first_gsi == 0);
    CHECK(k_madt.io_apics[1].id == 6 && k_madt.io_apics[1].phys == 0xFEC01000);
    CHECK(k_madt.io_apics[1].first_gsi == 24);
    CHECK(is_irq(0, 2, false, false));
    CHECK(is_irq(1, 1, false, false));
    CHECK(is_irq(9, 9, false, true));
    CHECK(is_irq(10, 30, true, true));
    CHECK(is_irq(11, 11, false, false));
    CHECK(is_irq(15, 15, false, false));
    CHECK(strcmp(printed, "[info]  ACPI lists 2 CPU cores and 2 I/O APICs\n"
                          "[debug]   local APICs at 0xfee00000, with legacy interrupt controllers\n"
                          "[debug]   I/O APIC 5 at 0xfec00000, interrupts from 0\n"
                          "[debug]   I/O APIC 6 at 0xfec01000, interrupts from 24\n"
                          "[debug]   IRQ 0 is interrupt 2, active high, edge-triggered\n"
                          "[debug]   IRQ 9 is interrupt 9, active high, level-triggered\n"
                          "[debug]   IRQ 10 is interrupt 30, active low, level-triggered\n") == 0);
}

static void test_many_cores(void)
{
    // Large numbers need the newer entries. Cores can also be in both kinds.
    reset(0);
    add_cpu(0, 0, 1);
    add_cpu(1, 0xFF, 1); // Does not exist
    add_x2apic(0, 0, 1);
    add_x2apic(700, 0x12345, 1);
    add_x2apic(701, 0x12346, 0);
    add_x2apic(702, 0xFFFFFFFF, 1);
    ADD(5, 12, 0, 0, U32(0xFEE00000), U32(0x12));
    ADD(10, 12, U16(3), U32(700), 1, 0, 0, 0);
    ADD(4, 6, 0, U16(0), 0);
    start(2);
    CHECK(!k_madt.has_legacy_pics);
    CHECK(k_madt.lapic_phys == 0x12FEE00000);
    CHECK(k_madt.cpu_count == 2);
    CHECK(is_cpu(0, 0, 0, 0, false));
    CHECK(is_cpu(1, 700, 0x12345, 1, true));
    CHECK(!strstr(printed, "[warn]"));

    // For every core, in the newer kind of entry. No entry means no NMI.
    reset(0);
    add_cpu(0, 0, 1);
    add_x2apic(700, 0x12345, 1);
    start(2);
    CHECK(is_cpu(0, 0, 0, MADT_NO_NMI, false));
    CHECK(is_cpu(1, 700, 0x12345, MADT_NO_NMI, false));
    ADD(10, 12, U16(0), U32(0xFFFFFFFF), 1, 0, 0, 0);
    start(2);
    CHECK(is_cpu(0, 0, 0, 1, false));
    CHECK(is_cpu(1, 700, 0x12345, 1, false));

    // One core and one I/O APIC more than there is room for.
    reset(0);
    for (uint32_t i = 0; i <= MADT_MAX_IO_APICS; i++) {
        ADD(1, 12, i, 0, U32(0xFEC00000), U32(0));
    }
    for (uint32_t i = 0; i < 200; i++) {
        add_cpu(i, i, 1);
    }
    for (uint32_t i = 200; i <= MADT_MAX_CPUS; i++) {
        add_x2apic(i, i, 1);
    }
    start(MADT_MAX_CPUS);
    CHECK(k_madt.io_apic_count == MADT_MAX_IO_APICS);
    CHECK(strstr(printed, "[warn]  ignoring I/O APIC 16: there are too many\n"));
    CHECK(k_madt.cpu_count == MADT_MAX_CPUS);
    CHECK(strstr(printed, "[warn]  ignoring the CPU core with APIC ID 256: there are too many\n"));
}

// Whether the entry in between was ignored with this warning, but not those around it.
static bool skips(const char *warning)
{
    add_cpu(1, 1, 1);
    start(2);
    return k_madt.cpu_count == 2 && k_madt.io_apic_count == 0 && is_irq(1, 1, false, false) &&
           is_cpu(0, 0, 0, MADT_NO_NMI, false) && strstr(printed, warning);
}

// Whether reading stopped at the last entry, and kept what came before it.
static bool stops(void)
{
    start(1);
    return k_madt.cpu_count == 1 &&
           strstr(printed, "[warn]  the ACPI list of CPU cores and APICs is damaged\n");
}

static void test_broken(void)
{
    static const uint8_t sizes[] = {
        [0] = 8, [1] = 12, [2] = 10, [4] = 6, [5] = 12, [9] = 16, [10] = 12};

    // Every type that we read, one byte too short.
    for (uint8_t type = 0; type < sizeof(sizes); type++) {
        uint8_t entry[16] = {type, sizes[type] - 1, 0xFF, 0xFF, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};

        if (sizes[type]) {
            reset(0);
            add_cpu(0, 0, 1);
            add(entry, sizes[type] - 1);
            CHECK(skips("it is too short\n"));
            CHECK(k_madt.lapic_phys == 0xFEE00000);
        }
    }

    reset(0);
    add_cpu(0, 0, 1);
    ADD(1, 12, 5, 0, U32(0), U32(0));
    CHECK(skips("[warn]  ignoring I/O APIC 5: it has no address\n"));
    reset(0);
    add_cpu(0, 0, 1);
    ADD(2, 10, 0, 16, U32(2), U16(0));
    CHECK(skips("[warn]  ignoring the ACPI entry for IRQ 16 of bus 0: it cannot exist\n"));
    reset(0);
    add_cpu(0, 0, 1);
    ADD(2, 10, 3, 1, U32(2), U16(0));
    CHECK(skips("[warn]  ignoring the ACPI entry for IRQ 1 of bus 3: it cannot exist\n"));
    reset(0);
    add_cpu(0, 0, 1);
    ADD(4, 6, 0xFF, U16(0), 2);
    CHECK(skips("[warn]  ignoring an ACPI entry for APIC input 2: it cannot exist\n"));

    // Lengths that lead nowhere, or past the end of the table.
    reset(0);
    add_cpu(0, 0, 1);
    ADD(0, 0, 1, 1, U32(1));
    CHECK(stops());
    reset(0);
    add_cpu(0, 0, 1);
    ADD(0x80, 1, 1, 1);
    CHECK(stops());
    reset(0);
    add_cpu(0, 0, 1);
    ADD(0, 8, 1, 1);
    CHECK(stops());
    reset(0);
    add_cpu(0, 0, 1);
    ADD(0);
    CHECK(stops());

    // No table, or not even the start of one. IRQs still get their normal numbers.
    reset(0);
    size = 7;
    start(1);
    CHECK(strcmp(printed, "[warn]  ACPI does not list the CPU cores and interrupt controllers\n") ==
          0);
    CHECK(k_madt.cpu_count == 0 && k_madt.lapic_phys == 0);
    CHECK(is_irq(0, 0, false, false) && is_irq(15, 15, false, false));

    reset(0);
    add_cpu(0, 0, 1);
    start(4);
    CHECK(strstr(printed, "[warn]  the bootloader found 4 CPU cores, but ACPI lists 1\n"));
}

void test_madt(void)
{
    test_normal();
    test_many_cores();
    test_broken();
    clear_printed();
}
