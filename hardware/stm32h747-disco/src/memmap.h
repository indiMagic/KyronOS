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

/* Extra memory a running Pod may ask for. It overlaps the staging area, which only the Menu
 * uses, and no Pod runs then. */
#define POD_BIG_ADDR 0xD1000000U
#define POD_BIG_SIZE 0x01000000U

/* The 128 MB of external flash, memory mapped: Pods, then general storage, then settings.
 * The Pod store starts at the start of the flash, so that one protection region can fence a
 * large Pod. */
#define QSPI_ADDR 0x90000000U
#define QSPI_SIZE 0x08000000U
#define POD_STORE_ADDR QSPI_ADDR   /* Pod code and icons, executed in place */
#define POD_PLACE_SIZE 0x00020000U /* a block: the flash erase size; a Pod takes one or more */
#define POD_PLACE_COUNT 808U       /* 101 MB */
/* General storage (LittleFS), 26 MB: files of Pods and of the system, images, music and logs. */
#define FS_ADDR (POD_STORE_ADDR + POD_PLACE_COUNT * POD_PLACE_SIZE)
#define FS_BLOCK_SIZE 0x2000U /* the smallest erase of the two chips together */
#define FS_BLOCKS 3328U
/* Settings: the last 1 MB. It holds the two copies of embrin.cfg, a block each. */
#define CONFIG_ADDR (FS_ADDR + FS_BLOCKS * FS_BLOCK_SIZE)
#define CONFIG_SIZE 0x00100000U
_Static_assert(CONFIG_ADDR + CONFIG_SIZE == QSPI_ADDR + QSPI_SIZE, "the flash layout does not add up");

/* Blocks the JPEG decoder gives, before they are turned into pixels. */
#define JPEG_MCU_ADDR (SDRAM_ADDR + 0x00500000U)
#define JPEG_MCU_SIZE 0x00200000U

/* Sound buffers: D2 SRAM, only while sound plays. */
#define AUDIO_RAM_ADDR 0x30000000U
#define AUDIO_RAM_SIZE 0x00030000U

/* Ethernet: D2 SRAM above the sound buffers, only while the driver runs. The DMA descriptors, the
 * packet buffers, the network task's stack and lwIP's heap share one non-cacheable 64 KB region. */
#define ETH_RAM_ADDR 0x30030000U
#define ETH_RAM_SIZE 0x00010000U
#define ETH_HEAP_SIZE (24U * 1024U)
#define ETH_HEAP_ADDR (ETH_RAM_ADDR + ETH_RAM_SIZE - ETH_HEAP_SIZE)

/* Where a .kpod file is loaded and checked before it is written to flash. */
#define STAGING_ADDR 0xD0800000U
#define STAGING_SIZE 0x01800000U /* to the end of SDRAM */

/* Sensor buffers: the upper half of D3 SRAM, which BDMA can reach. */
#define SENSOR_RAM_ADDR 0x38008000U
#define SENSOR_RAM_SIZE 0x00008000U
/* Buffers of the header-pin drivers: the lower half of D3 SRAM. */
#define IO_RAM_ADDR 0x38000000U
#define IO_RAM_SIZE 0x00004000U

#endif
