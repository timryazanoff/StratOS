ENTRY(s15_start)

SECTIONS
{
    . = 0x8000;

    .text : {
        KEEP(*(.text_entry))
        *(.text*)
    }

    .rodata : { *(.rodata*) }
    .data   : { *(.data*) }

    .bss : {
        __bss_start = .;
        *(.bss*)
        *(COMMON)
        __bss_end = .;
    }

    /DISCARD/ : {
        *(.eh_frame*)
        *(.comment)
        *(.note*)
        *(.iplt*)
        *(.rela*)
    }
}