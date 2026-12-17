/* Board memory map. The Pod slot must match linker/pod_memory.ld. */
#ifndef MEMMAP_H
#define MEMMAP_H

#define POD_SLOT_ADDR 0xD0400000U /* first 4 MB of SDRAM are kept for framebuffers */
#define POD_SLOT_SIZE 0x00400000U

#endif
