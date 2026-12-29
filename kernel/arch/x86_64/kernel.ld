/*
 * Kernel memory layout.
 *
 * Every section starts on its own page, because page permissions apply to
 * whole pages.
 */

ENTRY(kmain)

PHDRS
{
    text   PT_LOAD FLAGS(5); /* read + execute */
    rodata PT_LOAD FLAGS(4); /* read */
    data   PT_LOAD FLAGS(6); /* read + write */
}

SECTIONS
{
    . = 0xFFFFFFFF80000000;

    .text : { *(.text .text.*) } :text

    . = ALIGN(0x1000);
    .rodata : { *(.rodata .rodata.*) } :rodata

    /* Limine searches between the two markers, then writes its answers here. */
    . = ALIGN(0x1000);
    .limine_requests : {
        KEEP(*(.limine_requests_start))
        KEEP(*(.limine_requests))
        KEEP(*(.limine_requests_end))
    } :data

    . = ALIGN(0x1000);
    .data : { *(.data .data.*) } :data

    . = ALIGN(0x1000);
    .bss : { *(.bss .bss.*) *(COMMON) } :data

    /DISCARD/ : { *(.comment) *(.note .note.*) *(.eh_frame*) }
}
