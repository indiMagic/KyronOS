/* Sections of a native Pod. The port's pod_memory.ld, included first, defines the POD region. */
ENTRY(pod_start)

__pod_stack_size = DEFINED(__pod_stack_size) ? __pod_stack_size : 16K;

SECTIONS
{
    .text :
    {
        __pod_load_addr = .;
        KEEP(*(.pod_header))
        *(.text*)
        *(.glue_7)
        *(.glue_7t)
    } >POD

    .rodata : { . = ALIGN(4); *(.rodata*) . = ALIGN(4); } >POD
    .ARM.exidx : { *(.ARM.exidx*) } >POD

    .data :
    {
        . = ALIGN(4);
        *(.data*)
        . = ALIGN(4);
        __pod_image_end = .;
    } >POD

    .bss (NOLOAD) :
    {
        . = ALIGN(8);
        __bss_start__ = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(8);
        __bss_end__ = .;
    } >POD

    .stack (NOLOAD) :
    {
        . = ALIGN(8);
        . = . + __pod_stack_size;
        __pod_stack_top = .;
    } >POD

    __pod_image_size = __pod_image_end - __pod_load_addr;
    __pod_mem_size = __pod_stack_top - __pod_load_addr;
}
