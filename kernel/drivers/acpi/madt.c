/*
 * File: madt.c
 * Description: Reads the CPU cores and interrupt controllers from the ACPI table called the MADT.
 *
 * After a short start, the table is a list of entries of different types and
 * lengths. See the ACPI Specification, "Multiple APIC Description Table (MADT)".
 *
 * Future features:
 *   - Read non-maskable interrupts that arrive through an I/O APIC
 */

#include "madt.h"
#include "acpi.h"
#include "log.h"

#define HAS_LEGACY_PICS (1 << 0) // In the flags of the table.
#define CPU_ENABLED     (1 << 0) // In the flags of a CPU core.

// In the flags of an interrupt. Without these, it works the way that is normal for its kind.
#define POLARITY_MASK   0x3
#define ACTIVE_LOW      0x3
#define TRIGGER_MASK    0xC
#define LEVEL_TRIGGERED 0xC

#define ISA_BUS       0
#define NO_LAPIC      0xFF       // Used by some firmware for cores that do not exist.
#define NO_X2APIC     0xFFFFFFFF // The same, in the newer kind of entry.
#define EVERY_CPU     0xFF
#define EVERY_CPU_X2  0xFFFFFFFF
#define NMI_PIN_COUNT 2

enum entry_type {
    ENTRY_LAPIC = 0,
    ENTRY_IO_APIC = 1,
    ENTRY_ISA_IRQ = 2,
    ENTRY_LAPIC_NMI = 4,
    ENTRY_LAPIC_ADDRESS = 5,
    ENTRY_X2APIC = 9,
    ENTRY_X2APIC_NMI = 10,
};

struct table {
    struct acpi_table header;
    uint32_t lapic_phys;
    uint32_t flags;
} __attribute__((packed));

struct entry {
    uint8_t type;
    uint8_t length; // In bytes, including these two.
} __attribute__((packed));

struct lapic_entry {
    struct entry entry;
    uint8_t acpi_id;
    uint8_t lapic_id;
    uint32_t flags;
} __attribute__((packed));

struct io_apic_entry {
    struct entry entry;
    uint8_t id;
    uint8_t reserved;
    uint32_t phys;
    uint32_t first_gsi;
} __attribute__((packed));

struct isa_irq_entry {
    struct entry entry;
    uint8_t bus;
    uint8_t irq;
    uint32_t gsi;
    uint16_t flags;
} __attribute__((packed));

struct lapic_nmi_entry {
    struct entry entry;
    uint8_t acpi_id;
    uint16_t flags;
    uint8_t pin;
} __attribute__((packed));

struct lapic_address_entry {
    struct entry entry;
    uint16_t reserved;
    uint64_t phys;
} __attribute__((packed));

struct x2apic_entry {
    struct entry entry;
    uint16_t reserved;
    uint32_t lapic_id;
    uint32_t flags;
    uint32_t acpi_id;
} __attribute__((packed));

struct x2apic_nmi_entry {
    struct entry entry;
    uint16_t flags;
    uint32_t acpi_id;
    uint8_t pin;
    uint8_t reserved[3];
} __attribute__((packed));

struct madt madt;

static bool is_active_low(uint16_t flags)
{
    return (flags & POLARITY_MASK) == ACTIVE_LOW;
}

static void add_cpu(uint32_t acpi_id, uint32_t lapic_id, uint32_t flags)
{
    // Firmware often lists more cores than the CPU has, with this turned off.
    if (!(flags & CPU_ENABLED)) {
        return;
    }
    // Some firmware lists every core twice, once in each kind of entry.
    for (size_t i = 0; i < madt.cpu_count; i++) {
        if (madt.cpus[i].lapic_id == lapic_id) {
            return;
        }
    }
    if (madt.cpu_count == MADT_MAX_CPUS) {
        kprintf(LOG_WARN, "ignoring the CPU core with APIC ID %u: there are too many", lapic_id);
        return;
    }
    madt.cpus[madt.cpu_count++] = (struct madt_cpu){
        .acpi_id = acpi_id,
        .lapic_id = lapic_id,
        .nmi_pin = MADT_NO_NMI,
    };
}

static void add_io_apic(const struct io_apic_entry *entry)
{
    if (!entry->phys) {
        kprintf(LOG_WARN, "ignoring I/O APIC %u: it has no address", entry->id);
        return;
    }
    if (madt.io_apic_count == MADT_MAX_IO_APICS) {
        kprintf(LOG_WARN, "ignoring I/O APIC %u: there are too many", entry->id);
        return;
    }
    madt.io_apics[madt.io_apic_count++] = (struct madt_io_apic){
        .phys = entry->phys,
        .id = entry->id,
        .first_gsi = entry->first_gsi,
    };
}

static void change_isa_irq(const struct isa_irq_entry *entry)
{
    if (entry->bus != ISA_BUS || entry->irq >= MADT_ISA_IRQS) {
        kprintf(LOG_WARN, "ignoring the ACPI entry for IRQ %u of bus %u: it cannot exist",
                entry->irq, entry->bus);
        return;
    }
    madt.isa_irqs[entry->irq] = (struct madt_isa_irq){
        .gsi = entry->gsi,
        .active_low = is_active_low(entry->flags),
        .level_triggered = (entry->flags & TRIGGER_MASK) == LEVEL_TRIGGERED,
    };
}

static void set_nmi(bool every_cpu, uint32_t acpi_id, uint8_t pin, uint16_t flags)
{
    if (pin >= NMI_PIN_COUNT) {
        kprintf(LOG_WARN, "ignoring an ACPI entry for APIC input %u: it cannot exist", pin);
        return;
    }
    for (size_t i = 0; i < madt.cpu_count; i++) {
        if (every_cpu || madt.cpus[i].acpi_id == acpi_id) {
            madt.cpus[i].nmi_pin = pin;
            madt.cpus[i].nmi_active_low = is_active_low(flags);
        }
    }
}

// The shortest that an entry can be. 0 for types that we do not use.
static size_t entry_size(uint8_t type)
{
    switch (type) {
    case ENTRY_LAPIC:
        return sizeof(struct lapic_entry);
    case ENTRY_IO_APIC:
        return sizeof(struct io_apic_entry);
    case ENTRY_ISA_IRQ:
        return sizeof(struct isa_irq_entry);
    case ENTRY_LAPIC_NMI:
        return sizeof(struct lapic_nmi_entry);
    case ENTRY_LAPIC_ADDRESS:
        return sizeof(struct lapic_address_entry);
    case ENTRY_X2APIC:
        return sizeof(struct x2apic_entry);
    case ENTRY_X2APIC_NMI:
        return sizeof(struct x2apic_nmi_entry);
    default:
        return 0;
    }
}

static void read_hardware(const struct entry *entry)
{
    const void *data = entry;

    switch (entry->type) {
    case ENTRY_LAPIC: {
        const struct lapic_entry *lapic = data;

        if (lapic->lapic_id != NO_LAPIC) {
            add_cpu(lapic->acpi_id, lapic->lapic_id, lapic->flags);
        }
        break;
    }
    case ENTRY_X2APIC: {
        const struct x2apic_entry *x2apic = data;

        if (x2apic->lapic_id != NO_X2APIC) {
            add_cpu(x2apic->acpi_id, x2apic->lapic_id, x2apic->flags);
        }
        break;
    }
    case ENTRY_IO_APIC:
        add_io_apic(data);
        break;
    case ENTRY_ISA_IRQ:
        change_isa_irq(data);
        break;
    case ENTRY_LAPIC_ADDRESS:
        madt.lapic_phys = ((const struct lapic_address_entry *)data)->phys;
        break;
    }
}

static void read_nmi(const struct entry *entry)
{
    const void *data = entry;

    switch (entry->type) {
    case ENTRY_LAPIC_NMI: {
        const struct lapic_nmi_entry *nmi = data;

        set_nmi(nmi->acpi_id == EVERY_CPU, nmi->acpi_id, nmi->pin, nmi->flags);
        break;
    }
    case ENTRY_X2APIC_NMI: {
        const struct x2apic_nmi_entry *nmi = data;

        set_nmi(nmi->acpi_id == EVERY_CPU_X2, nmi->acpi_id, nmi->pin, nmi->flags);
        break;
    }
    }
}

// Pass each entry to 'read', and stop at the first one that cannot be right.
static void for_each_entry(const struct table *table, void (*read)(const struct entry *entry),
                           bool report)
{
    const uint8_t *at = (const uint8_t *)(table + 1);
    const uint8_t *end = (const uint8_t *)table + table->header.length;

    while (at < end) {
        const struct entry *entry = (const struct entry *)at;
        size_t left = end - at;

        // A length of 0 would keep us here forever.
        if (left < sizeof(*entry) || entry->length < sizeof(*entry) || entry->length > left) {
            if (report) {
                kprintf(LOG_WARN, "the ACPI list of CPU cores and APICs is damaged");
            }
            return;
        }
        if (entry->length >= entry_size(entry->type)) {
            read(entry);
        } else if (report) {
            kprintf(LOG_WARN, "ignoring an ACPI entry of type %u: it is too short", entry->type);
        }
        at += entry->length;
    }
}

static void log_details(void)
{
    kprintf(LOG_INFO, "ACPI lists %zu CPU cores and %zu I/O APICs", madt.cpu_count,
            madt.io_apic_count);
    kprintf(LOG_DEBUG, "  local APICs at 0x%lx, %s legacy interrupt controllers", madt.lapic_phys,
            madt.has_legacy_pics ? "with" : "no");
    for (size_t i = 0; i < madt.io_apic_count; i++) {
        kprintf(LOG_DEBUG, "  I/O APIC %u at 0x%lx, interrupts from %u", madt.io_apics[i].id,
                madt.io_apics[i].phys, madt.io_apics[i].first_gsi);
    }
    for (size_t i = 0; i < MADT_ISA_IRQS; i++) {
        const struct madt_isa_irq *irq = &madt.isa_irqs[i];

        if (irq->gsi != i || irq->active_low || irq->level_triggered) {
            kprintf(LOG_DEBUG, "  IRQ %zu is interrupt %u, active %s, %s-triggered", i, irq->gsi,
                    irq->active_low ? "low" : "high", irq->level_triggered ? "level" : "edge");
        }
    }
}

void madt_init(void)
{
    const struct table *table = (const struct table *)acpi_find("APIC");

    madt = (struct madt){0};
    // Interrupts of the original PC keep their numbers, unless an entry says otherwise.
    for (uint32_t i = 0; i < MADT_ISA_IRQS; i++) {
        madt.isa_irqs[i].gsi = i;
    }
    if (!table || table->header.length < sizeof(*table)) {
        kprintf(LOG_WARN, "ACPI does not list the CPU cores and interrupt controllers");
        return;
    }
    madt.lapic_phys = table->lapic_phys;
    madt.has_legacy_pics = table->flags & HAS_LEGACY_PICS;

    // Twice, because an NMI entry can come before the CPU core that it is about.
    for_each_entry(table, read_hardware, true);
    for_each_entry(table, read_nmi, false);

    log_details();
    // The bootloader read the same table, and already started the other cores.
    if (madt.cpu_count != boot_info.cpu_count) {
        kprintf(LOG_WARN, "the bootloader found %zu CPU cores, but ACPI lists %zu",
                boot_info.cpu_count, madt.cpu_count);
    }
}
