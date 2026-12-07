ENTRY(program_entry)

MEMORY
{
    NOR     (rx) : ORIGIN = 0x60000000, LENGTH = 1M
    APP_RAM (rw) : ORIGIN = 0x20000000, LENGTH = 112K
}

SECTIONS
{
    .entry ORIGIN(NOR) :
    {
        KEEP(*(.text.entry))
    } > NOR

    .text : { *(.text .text.*) } > NOR
    .rodata : { *(.rodata .rodata.*) } > NOR

    .data : ALIGN(4)
    {
        _sdata = .;
        *(.data .data.*)
        . = ALIGN(4);
        _edata = .;
    } > APP_RAM AT> NOR
    _sidata = LOADADDR(.data);

    .bss (NOLOAD) : ALIGN(4)
    {
        _sbss = .;
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
    } > APP_RAM
}

ASSERT(program_entry == ORIGIN(NOR), "program_entry must start at the NOR base")
