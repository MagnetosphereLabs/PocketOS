ENTRY(_start)
MEMORY { slow (rwx) : ORIGIN = 0, LENGTH = 0x1700 }
SECTIONS {
    .text : {
        KEEP(*(.text.entry))
        *(.text .text.*)
        *(.rodata .rodata.* .srodata .srodata.*)
        . = ALIGN(4);
    } > slow
    .data : { *(.data .data.* .sdata .sdata.*) } > slow
    .bss (NOLOAD) : { *(.bss .bss.* .sbss .sbss.* COMMON) } > slow
    __stack_top = 0x1b00;
    ASSERT(_start == 0, "ULP entry moved")
    ASSERT(SIZEOF(.text) <= 0x1700, "ULP code would overlap the stack")
    ASSERT(SIZEOF(.data) + SIZEOF(.bss) == 0, "Keep ULP globals inside the shared mailbox")
}
