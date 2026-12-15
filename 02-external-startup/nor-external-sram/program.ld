ENTRY(program_entry)

MEMORY
{
    NOR      (rx) : ORIGIN = 0x60000000, LENGTH = 1M
    APP_RAM  (rw) : ORIGIN = 0x20000000, LENGTH = 112K
    EXT_SRAM (rw) : ORIGIN = 0x64000000, LENGTH = 1M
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
    } > EXT_SRAM AT> NOR
    _sidata = LOADADDR(.data);

    .bss (NOLOAD) : ALIGN(4)
    {
        _sbss = .;
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
    } > EXT_SRAM
}

ASSERT(program_entry == ORIGIN(NOR), "program_entry must start at the NOR base")
