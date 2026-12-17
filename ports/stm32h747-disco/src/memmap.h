/* Board memory map. The Pod store and Pod RAM must match ../pod_memory.cmake. */
#ifndef MEMMAP_H
#define MEMMAP_H

#define SDRAM_ADDR 0xD0000000U
#define FRAMEBUFFER_0 SDRAM_ADDR
#define FRAMEBUFFER_1 (SDRAM_ADDR + 0x00200000U)

#define POD_RAM_ADDR 0xD0400000U /* stack, variables and heap of the running Pod */
#define POD_RAM_SIZE 0x00400000U

#define QSPI_ADDR 0x90000000U       /* 128 MB of external flash, memory mapped */
#define POD_STORE_ADDR 0x97000000U  /* Pod code and icons, executed in place */
#define POD_PLACE_SIZE 0x00040000U
#define POD_PLACE_COUNT 8U

#endif
