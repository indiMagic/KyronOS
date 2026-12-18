/* EmbrinOS executes in place from internal flash: code and constants in the first 1.75 MB (bank 1
 * and the first six sectors of bank 2), variables in DTCM. The last 256 KB of bank 2 are left for
 * the older image that copies itself to RAM (flash.ps1), which stays as a fallback. */
ENTRY(Reset_Handler)

MEMORY
{
    FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 1792K
    DTCM  (rw) : ORIGIN = 0x20000000, LENGTH = 128K  /* data, heap, stack */
}

_estack = ORIGIN(DTCM) + LENGTH(DTCM);
_Min_Heap_Size = 4K;
_Min_Stack_Size = 8K;

SECTIONS
{
    .isr_vector : { . = ALIGN(1024); KEEP(*(.isr_vector)) . = ALIGN(4); KEEP(*(.marker)) . = ALIGN(4); } >FLASH

    .text :
    {
        . = ALIGN(4);
        *(.text*)
        *(.glue_7)
        *(.glue_7t)
        KEEP(*(.init))
        KEEP(*(.fini))
        . = ALIGN(4);
    } >FLASH

    .rodata : { . = ALIGN(4); *(.rodata*) . = ALIGN(4); } >FLASH
    .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } >FLASH
    .ARM.exidx : { __exidx_start = .; *(.ARM.exidx*) __exidx_end = .; } >FLASH

    .preinit_array : { PROVIDE_HIDDEN(__preinit_array_start = .); KEEP(*(.preinit_array*)) PROVIDE_HIDDEN(__preinit_array_end = .); } >FLASH
    .init_array : { PROVIDE_HIDDEN(__init_array_start = .); KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array*)) PROVIDE_HIDDEN(__init_array_end = .); } >FLASH
    .fini_array : { PROVIDE_HIDDEN(__fini_array_start = .); KEEP(*(SORT(.fini_array.*))) KEEP(*(.fini_array*)) PROVIDE_HIDDEN(__fini_array_end = .); } >FLASH

    _sidata = LOADADDR(.data);
    .data :
    {
        . = ALIGN(4);
        _sdata = .;
        *(.data*)
        . = ALIGN(4);
        _edata = .;
    } >DTCM AT> FLASH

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
