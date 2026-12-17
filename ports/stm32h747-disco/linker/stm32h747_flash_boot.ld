/* The boot code and the RAM image it carries: the last 256 KB of flash bank 2. */
ENTRY(start)
MEMORY
{
    FLASH (rx) : ORIGIN = 0x081C0000, LENGTH = 256K
}
SECTIONS
{
    .isr_vector : { KEEP(*(.isr_vector)) } >FLASH
    .text : { *(.text*) *(.rodata*) } >FLASH
    .image : { KEEP(*(.image)) } >FLASH
}
