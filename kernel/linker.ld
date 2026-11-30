ENTRY(_start)

SECTIONS
{
    /* The bootloader loads us at 0x20000 */
    . = 0x100000;          /* was 0x20000 */
    _kernel_load = .;      

    .text : ALIGN(4)
    {
        *(.text)
    }

    .rodata : ALIGN(4)
    {
        *(.rodata*)
    }

    .data : ALIGN(4)
    {
        *(.data)
    }

    .bss : ALIGN(4)
    {
        _bss_start = .;
        *(COMMON)
        *(.bss)
        _bss_end = .;
    }
}