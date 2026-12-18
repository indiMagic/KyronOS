/* M0: everything runs from internal RAM. Nothing is placed in flash. */
ENTRY(Reset_Handler)

MEMORY
{
    AXI_SRAM (rwx) : ORIGIN = 0x24000000, LENGTH = 256K  /* code, constants; above it is Pod RAM */
    DTCM     (rw)  : ORIGIN = 0x20000000, LENGTH = 128K  /* data, heap, stack */
}

_estack = ORIGIN(DTCM) + LENGTH(DTCM);
_Min_Heap_Size = 4K;
_Min_Stack_Size = 8K;

SECTIONS
{
    .isr_vector : { . = ALIGN(1024); KEEP(*(.isr_vector)) . = ALIGN(4); KEEP(*(.marker)) . = ALIGN(4); } >AXI_SRAM

    .text :
    {
        . = ALIGN(4);
        *(.text*)
        *(.glue_7)
        *(.glue_7t)
        KEEP(*(.init))
        KEEP(*(.fini))
        . = ALIGN(4);
    } >AXI_SRAM

    .rodata : { . = ALIGN(4); *(.rodata*) . = ALIGN(4); } >AXI_SRAM
    .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } >AXI_SRAM
    .ARM.exidx : { __exidx_start = .; *(.ARM.exidx*) __exidx_end = .; } >AXI_SRAM

    .preinit_array : { PROVIDE_HIDDEN(__preinit_array_start = .); KEEP(*(.preinit_array*)) PROVIDE_HIDDEN(__preinit_array_end = .); } >AXI_SRAM
    .init_array : { PROVIDE_HIDDEN(__init_array_start = .); KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array*)) PROVIDE_HIDDEN(__init_array_end = .); } >AXI_SRAM
    .fini_array : { PROVIDE_HIDDEN(__fini_array_start = .); KEEP(*(SORT(.fini_array.*))) KEEP(*(.fini_array*)) PROVIDE_HIDDEN(__fini_array_end = .); } >AXI_SRAM

    _sidata = LOADADDR(.data);
    .data :
    {
        . = ALIGN(4);
        _sdata = .;
        *(.data*)
        . = ALIGN(4);
        _edata = .;
    } >DTCM AT> AXI_SRAM

    .bss (NOLOAD) :
    {
        . = ALIGN(4);
        _sbss = .;
        __bss_start__ = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
        __bss_end__ = .;
    } >DTCM

    ._user_heap_stack (NOLOAD) :
    {
        . = ALIGN(8);
        PROVIDE(end = .);
        PROVIDE(_end = .);
        . = . + _Min_Heap_Size + _Min_Stack_Size;
        . = ALIGN(8);
    } >DTCM
}
