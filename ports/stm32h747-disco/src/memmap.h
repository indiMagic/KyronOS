/* Board memory map. The Pod slot must match linker/pod_memory.ld. */
#ifndef MEMMAP_H
#define MEMMAP_H

#define POD_SLOT_ADDR 0xD0400000U /* first 4 MB of SDRAM are kept for framebuffers */
#define POD_SLOT_SIZE 0x00400000U
#define SDRAM_ADDR 0xD0000000U
#define FRAMEBUFFER_0 SDRAM_ADDR
#define FRAMEBUFFER_1 (SDRAM_ADDR + 0x00200000U)
/* Pod images, until they can be stored in QSPI flash. Lost at reset. */
#define POD_STORE_ADDR 0xD0800000U
#define POD_STORE_SIZE 0x00010000U
#define POD_STORE_COUNT 8U

#endif
