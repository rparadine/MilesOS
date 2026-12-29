/*
 * File: boot.h
 * Description: Describes what the bootloader told us, copied into the kernel's own memory.
 *
 * Only boot.c knows about Limine. Addresses here are physical, because
 * Limine's mapping of memory goes away once the kernel builds its own.
 *
 * Future features:
 *   - Tell the kernel whether it is running live or installed
 *   - Pass along the files that make up the live system
 *   - Show a readable error screen when startup fails
 */

#ifndef MILESOS_BOOT_H
#define MILESOS_BOOT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BOOT_MAX_MEMORY_REGIONS 512
#define BOOT_MAX_MODULES        16
#define BOOT_MAX_CPUS           256
#define BOOT_MAX_ENTROPY        8

enum boot_firmware {
    BOOT_FIRMWARE_UNKNOWN,
    BOOT_FIRMWARE_BIOS,
    BOOT_FIRMWARE_UEFI32,
    BOOT_FIRMWARE_UEFI64,
};

enum boot_memory_type {
    BOOT_MEMORY_RESERVED,           // Also used for any type we do not recognize
    BOOT_MEMORY_USABLE,
    BOOT_MEMORY_ACPI_RECLAIMABLE,
    BOOT_MEMORY_ACPI_NVS,
    BOOT_MEMORY_BAD,
    BOOT_MEMORY_BOOTLOADER,         // Reusable once nothing of Limine's is needed
    BOOT_MEMORY_KERNEL,             // The kernel and its modules
    BOOT_MEMORY_FRAMEBUFFER,
    BOOT_MEMORY_RESERVED_MAPPED,    // Firmware tables
};

struct boot_memory_region {
    uint64_t base;
    uint64_t length;
    enum boot_memory_type type;
};

struct boot_framebuffer {
    uint64_t phys;          // 0 if there is no usable screen
    uint64_t width;
    uint64_t height;
    uint64_t pitch;         // Bytes from one row to the next
    uint16_t bits_per_pixel;
    uint8_t red_size, red_shift;
    uint8_t green_size, green_shift;
    uint8_t blue_size, blue_shift;
};

struct boot_file {
    uint64_t phys; // 0 if missing
    uint64_t size;
    char path[128];
    char string[128];
};

struct boot_cpu {
    uint32_t acpi_id;
    uint32_t lapic_id;
    /*
     * Limine's struct limine_mp_info, used later to release this CPU.
     * It sits in BOOT_MEMORY_BOOTLOADER memory, where the CPU is waiting. That
     * memory must not be reused until the CPU has left it.
     */
    uint64_t parking_phys;
};

struct boot_info {
    char loader_name[32];
    char loader_version[32];
    char cmdline[1024];
    enum boot_firmware firmware;

    uint64_t direct_map; // Limine's mapping (virtual = physical + direct_map)
    uint64_t kernel_phys;
    uint64_t kernel_virt;

    size_t memory_region_count;
    size_t memory_regions_dropped; // Did not fit, so never use that memory
    struct boot_memory_region memory[BOOT_MAX_MEMORY_REGIONS];

    struct boot_framebuffer framebuffer;
    struct boot_file kernel_file;

    size_t module_count;
    size_t modules_dropped;
    struct boot_file modules[BOOT_MAX_MODULES];

    size_t cpu_count;
    size_t cpus_dropped;
    uint32_t bsp_lapic_id; // The CPU we started on
    bool x2apic;
    struct boot_cpu cpus[BOOT_MAX_CPUS];

    // Each of these is 0 if the machine does not have it.
    uint64_t rsdp_phys;
    uint64_t smbios32_phys;
    uint64_t smbios64_phys;
    uint64_t efi_system_table_phys;
    uint64_t tsc_hz;
    int64_t unix_time;

    size_t entropy_count;
    uint64_t entropy[BOOT_MAX_ENTROPY];
};

extern struct boot_info boot_info;

// Fill in boot_info and start the screen. Panics if the bootloader left out something essential.
void boot_init(void);

// Print a summary of boot_info.
void boot_log(void);

#endif
