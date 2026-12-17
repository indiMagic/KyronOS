/* Board memory map. The Pod store and Pod RAM must match ../pod_memory.cmake. */
#ifndef MEMMAP_H
#define MEMMAP_H

#define SDRAM_ADDR 0xD0000000U
#define FRAMEBUFFER_0 SDRAM_ADDR
#define FRAMEBUFFER_1 (SDRAM_ADDR + 0x00200000U)
/* What is drawn on; the two frame buffers hold it turned upright for the panel. */
#define CANVAS_ADDR (SDRAM_ADDR + 0x00300000U)

/* Stack, variables and heap of the running Pod: the upper half of AXI SRAM. */
#define POD_RAM_ADDR 0x24040000U
#define POD_RAM_SIZE 0x00040000U
/* The running Pod's drawing frame, too big for internal RAM. */
#define POD_FRAME_ADDR 0xD0400000U
#define POD_FRAME_SIZE 0x00100000U

#define QSPI_ADDR 0x90000000U       /* 128 MB of external flash, memory mapped */
#define POD_STORE_ADDR 0x97000000U  /* Pod code and icons, executed in place */
#define POD_PLACE_SIZE 0x00020000U /* a block: the flash erase size; a Pod takes one or more */
#define POD_PLACE_COUNT 124U       /* 15.5 MB */
/* The two copies of embrin.cfg, a block each, after the Pods. The last 256 KB of the flash
 * is not ours. */
#define CONFIG_ADDR (POD_STORE_ADDR + POD_PLACE_COUNT * POD_PLACE_SIZE)
/* Where a .kpod file is loaded and checked before it is written to flash. */
#define STAGING_ADDR 0xD0800000U
#define STAGING_SIZE 0x01000000U

/* Sensor buffers: the upper half of D3 SRAM, which BDMA can reach. */
#define SENSOR_RAM_ADDR 0x38008000U
#define SENSOR_RAM_SIZE 0x00008000U
/* Buffers of the header-pin drivers: the lower half of D3 SRAM. */
#define IO_RAM_ADDR 0x38000000U
#define IO_RAM_SIZE 0x00004000U

#endif
