/*
 * File: boot.c
 * Description: Talks to the Limine bootloader, fills in boot_info and starts the screen.
 *
 * Limine finds the requests below in the kernel file and fills in each
 * "response" pointer before starting us. See the Limine Boot Protocol:
 * https://github.com/limine-bootloader/limine-protocol
 *
 * Future features:
 *   - Load the live system from files provided by the bootloader
 *   - Support loading the kernel at a random address for security
 */

#include "boot.h"
#include "console.h"
#include "log.h"
#include "panic.h"
#include "string.h"

#include <limine.h>

#define PROTOCOL_REVISION 6

// volatile, because Limine changes these where the compiler cannot see it.
#define REQUEST __attribute__((used, section(".limine_requests"))) static volatile

__attribute__((used, section(".limine_requests_start"))) static volatile uint64_t requests_start[] =
    LIMINE_REQUESTS_START_MARKER;
__attribute__((used, section(".limine_requests_end"))) static volatile uint64_t requests_end[] =
    LIMINE_REQUESTS_END_MARKER;

REQUEST uint64_t base_revision[] = LIMINE_BASE_REVISION(PROTOCOL_REVISION);

REQUEST struct limine_bootloader_info_request loader_request = {
    .id = LIMINE_BOOTLOADER_INFO_REQUEST_ID,
};
REQUEST struct limine_executable_cmdline_request cmdline_request = {
    .id = LIMINE_EXECUTABLE_CMDLINE_REQUEST_ID,
};
REQUEST struct limine_firmware_type_request firmware_request = {
    .id = LIMINE_FIRMWARE_TYPE_REQUEST_ID,
};
REQUEST struct limine_hhdm_request hhdm_request = {
    .id = LIMINE_HHDM_REQUEST_ID,
};
REQUEST struct limine_executable_address_request address_request = {
    .id = LIMINE_EXECUTABLE_ADDRESS_REQUEST_ID,
};
REQUEST struct limine_memmap_request memmap_request = {
    .id = LIMINE_MEMMAP_REQUEST_ID,
};
REQUEST struct limine_framebuffer_request framebuffer_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID,
};
REQUEST struct limine_executable_file_request kernel_file_request = {
    .id = LIMINE_EXECUTABLE_FILE_REQUEST_ID,
};
REQUEST struct limine_module_request module_request = {
    .id = LIMINE_MODULE_REQUEST_ID,
};
REQUEST struct limine_mp_request mp_request = {
    .id = LIMINE_MP_REQUEST_ID,
    .flags = LIMINE_MP_REQUEST_X86_64_X2APIC,
};
REQUEST struct limine_rsdp_request rsdp_request = {
    .id = LIMINE_RSDP_REQUEST_ID,
};
REQUEST struct limine_smbios_request smbios_request = {
    .id = LIMINE_SMBIOS_REQUEST_ID,
};
REQUEST struct limine_efi_system_table_request efi_request = {
    .id = LIMINE_EFI_SYSTEM_TABLE_REQUEST_ID,
};
REQUEST struct limine_tsc_frequency_request tsc_request = {
    .id = LIMINE_TSC_FREQUENCY_REQUEST_ID,
};
REQUEST struct limine_date_at_boot_request date_request = {
    .id = LIMINE_DATE_AT_BOOT_REQUEST_ID,
};
REQUEST struct limine_entropy_request entropy_request = {
    .id = LIMINE_ENTROPY_REQUEST_ID,
    .value_count = BOOT_MAX_ENTROPY,
};

struct boot_info boot_info;

// Only for pointers into Limine's direct map, never for kernel addresses.
static uint64_t to_phys(const volatile void *p)
{
    if (!p) {
        return 0;
    }
    ASSERT_ALWAYS((uint64_t)p >= boot_info.direct_map);
    return (uint64_t)p - boot_info.direct_map;
}

// Limine leaves a pointer empty when it has nothing to say.
static void copy_string(char *to, size_t size, const char *from)
{
    strlcpy(to, from ? from : "", size);
}

// How many of 'count' items to keep. Records how many had to be left out.
static size_t limit(uint64_t count, size_t max, size_t *dropped)
{
    *dropped = count > max ? count - max : 0;
    return count > max ? max : count;
}

static enum boot_memory_type memory_type(uint64_t limine_type)
{
    switch (limine_type) {
    case LIMINE_MEMMAP_USABLE:
        return BOOT_MEMORY_USABLE;
    case LIMINE_MEMMAP_ACPI_RECLAIMABLE:
        return BOOT_MEMORY_ACPI_RECLAIMABLE;
    case LIMINE_MEMMAP_ACPI_NVS:
        return BOOT_MEMORY_ACPI_NVS;
    case LIMINE_MEMMAP_BAD_MEMORY:
        return BOOT_MEMORY_BAD;
    case LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE:
        return BOOT_MEMORY_BOOTLOADER;
    case LIMINE_MEMMAP_EXECUTABLE_AND_MODULES:
        return BOOT_MEMORY_KERNEL;
    case LIMINE_MEMMAP_FRAMEBUFFER:
        return BOOT_MEMORY_FRAMEBUFFER;
    case LIMINE_MEMMAP_RESERVED_MAPPED:
        return BOOT_MEMORY_RESERVED_MAPPED;
    default:
        return BOOT_MEMORY_RESERVED;
    }
}

static void copy_memory_map(const struct limine_memmap_response *map)
{
    struct boot_info *info = &boot_info;

    info->memory_region_count =
        limit(map->entry_count, BOOT_MAX_MEMORY_REGIONS, &info->memory_regions_dropped);
    for (size_t i = 0; i < info->memory_region_count; i++) {
        info->memory[i].base = map->entries[i]->base;
        info->memory[i].length = map->entries[i]->length;
        info->memory[i].type = memory_type(map->entries[i]->type);
    }
}

static void copy_framebuffer(const struct limine_framebuffer_response *response)
{
    struct boot_framebuffer *to = &boot_info.framebuffer;
    const struct limine_framebuffer *from;

    if (!response || response->framebuffer_count == 0) {
        return;
    }
    from = response->framebuffers[0];
    if (from->memory_model != LIMINE_FRAMEBUFFER_RGB) {
        return;
    }

    to->phys = to_phys(from->address);
    to->width = from->width;
    to->height = from->height;
    to->pitch = from->pitch;
    to->bits_per_pixel = from->bpp;
    to->red_size = from->red_mask_size;
    to->red_shift = from->red_mask_shift;
    to->green_size = from->green_mask_size;
    to->green_shift = from->green_mask_shift;
    to->blue_size = from->blue_mask_size;
    to->blue_shift = from->blue_mask_shift;
}

static void copy_file(struct boot_file *to, const struct limine_file *from)
{
    to->phys = to_phys(from->address);
    to->size = from->size;
    copy_string(to->path, sizeof(to->path), from->path);
    copy_string(to->string, sizeof(to->string), from->string);
}

static void copy_modules(const struct limine_module_response *response)
{
    struct boot_info *info = &boot_info;

    if (!response) {
        return;
    }
    info->module_count = limit(response->module_count, BOOT_MAX_MODULES, &info->modules_dropped);
    for (size_t i = 0; i < info->module_count; i++) {
        copy_file(&info->modules[i], response->modules[i]);
    }
}

static void copy_cpus(const struct limine_mp_response *response)
{
    struct boot_info *info = &boot_info;

    if (!response) {
        return;
    }
    info->bsp_lapic_id = response->bsp_lapic_id;
    info->x2apic = response->flags & LIMINE_MP_RESPONSE_X86_64_X2APIC;
    info->cpu_count = limit(response->cpu_count, BOOT_MAX_CPUS, &info->cpus_dropped);
    for (size_t i = 0; i < info->cpu_count; i++) {
        info->cpus[i].acpi_id = response->cpus[i]->processor_id;
        info->cpus[i].lapic_id = response->cpus[i]->lapic_id;
        info->cpus[i].parking_phys = to_phys(response->cpus[i]);
    }
}

static enum boot_firmware firmware_type(const struct limine_firmware_type_response *response)
{
    if (!response) {
        return BOOT_FIRMWARE_UNKNOWN;
    }
    switch (response->firmware_type) {
    case LIMINE_FIRMWARE_TYPE_X86BIOS:
        return BOOT_FIRMWARE_BIOS;
    case LIMINE_FIRMWARE_TYPE_EFI32:
        return BOOT_FIRMWARE_UEFI32;
    case LIMINE_FIRMWARE_TYPE_EFI64:
        return BOOT_FIRMWARE_UEFI64;
    default:
        return BOOT_FIRMWARE_UNKNOWN;
    }
}

static void copy_entropy(const struct limine_entropy_response *response)
{
    size_t ignored;

    if (!response) {
        return;
    }
    boot_info.entropy_count = limit(response->value_count, BOOT_MAX_ENTROPY, &ignored);
    for (size_t i = 0; i < boot_info.entropy_count; i++) {
        boot_info.entropy[i] = response->values[i];
    }
}

void boot_init(void)
{
    struct boot_info *info = &boot_info;

    if (!LIMINE_BASE_REVISION_SUPPORTED(base_revision)) {
        panic("cannot start: bootloader does not support Limine protocol revision 6");
    }
    if (!hhdm_request.response) {
        panic("cannot start: bootloader gave no direct map address");
    }
    // to_phys() needs this, so it comes first.
    info->direct_map = hhdm_request.response->offset;

    // Next is the screen, so that it can show any failure below.
    copy_framebuffer(framebuffer_request.response);
    if (!console_init(&info->framebuffer, (void *)(info->direct_map + info->framebuffer.phys))) {
        kprintf(LOG_WARN, "no usable screen");
    }

    if (!memmap_request.response || memmap_request.response->entry_count == 0) {
        panic("cannot start: bootloader gave no memory map");
    }
    if (!address_request.response) {
        panic("cannot start: bootloader gave no kernel address");
    }

    info->kernel_phys = address_request.response->physical_base;
    info->kernel_virt = address_request.response->virtual_base;
    copy_memory_map(memmap_request.response);

    // Everything below is optional and whatever is missing stays zero.
    if (loader_request.response) {
        copy_string(info->loader_name, sizeof(info->loader_name), loader_request.response->name);
        copy_string(info->loader_version, sizeof(info->loader_version),
                    loader_request.response->version);
    }
    if (cmdline_request.response) {
        copy_string(info->cmdline, sizeof(info->cmdline), cmdline_request.response->cmdline);
    }
    info->firmware = firmware_type(firmware_request.response);
    if (kernel_file_request.response) {
        copy_file(&info->kernel_file, kernel_file_request.response->executable_file);
    }
    copy_modules(module_request.response);
    copy_cpus(mp_request.response);
    if (rsdp_request.response) {
        info->rsdp_phys = to_phys(rsdp_request.response->address);
    }
    if (smbios_request.response) {
        info->smbios32_phys = to_phys(smbios_request.response->entry_32);
        info->smbios64_phys = to_phys(smbios_request.response->entry_64);
    }
    if (efi_request.response) {
        info->efi_system_table_phys = to_phys(efi_request.response->address);
    }
    if (tsc_request.response) {
        info->tsc_hz = tsc_request.response->frequency;
    }
    if (date_request.response) {
        info->unix_time = date_request.response->timestamp;
    }
    copy_entropy(entropy_request.response);
}

void boot_log(void)
{
    static const char *const firmware_names[] = {
        [BOOT_FIRMWARE_UNKNOWN] = "unknown firmware",
        [BOOT_FIRMWARE_BIOS] = "BIOS",
        [BOOT_FIRMWARE_UEFI32] = "32-bit UEFI",
        [BOOT_FIRMWARE_UEFI64] = "64-bit UEFI",
    };
    static const char *const type_names[] = {
        [BOOT_MEMORY_RESERVED] = "reserved",
        [BOOT_MEMORY_USABLE] = "usable",
        [BOOT_MEMORY_ACPI_RECLAIMABLE] = "ACPI tables",
        [BOOT_MEMORY_ACPI_NVS] = "ACPI storage",
        [BOOT_MEMORY_BAD] = "faulty",
        [BOOT_MEMORY_BOOTLOADER] = "bootloader",
        [BOOT_MEMORY_KERNEL] = "kernel and modules",
        [BOOT_MEMORY_FRAMEBUFFER] = "screen",
        [BOOT_MEMORY_RESERVED_MAPPED] = "firmware tables",
    };
    const struct boot_info *info = &boot_info;
    uint64_t usable = 0;

    kprintf(LOG_INFO, "started by %s %s on %s", info->loader_name, info->loader_version,
            firmware_names[info->firmware]);
    kprintf(LOG_INFO, "command line: \"%s\"", info->cmdline);
    kprintf(LOG_INFO, "kernel at %p, physical address 0x%lx", (void *)info->kernel_virt,
            info->kernel_phys);
    if (info->framebuffer.phys) {
        kprintf(LOG_INFO, "screen: %lux%lu, %u bits per pixel", info->framebuffer.width,
                info->framebuffer.height, info->framebuffer.bits_per_pixel);
    }
    kprintf(LOG_INFO, "%zu CPU cores, %zu modules", info->cpu_count, info->module_count);

    kprintf(LOG_DEBUG, "memory map:");
    for (size_t i = 0; i < info->memory_region_count; i++) {
        const struct boot_memory_region *region = &info->memory[i];

        kprintf(LOG_DEBUG, "  0x%012lx %10lu KiB  %s", region->base, region->length / 1024,
                type_names[region->type]);
        if (region->type == BOOT_MEMORY_USABLE) {
            usable += region->length;
        }
    }
    kprintf(LOG_INFO, "%lu MiB of memory is usable", usable / 1024 / 1024);

    if (info->memory_regions_dropped || info->modules_dropped || info->cpus_dropped) {
        kprintf(LOG_WARN, "too many to keep: %zu memory regions, %zu modules, %zu CPU cores",
                info->memory_regions_dropped, info->modules_dropped, info->cpus_dropped);
    }
}
