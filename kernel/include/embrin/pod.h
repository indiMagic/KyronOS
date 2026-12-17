/* Header at the start of a native Pod image in external flash. Code and icon stay in flash
 * and execute in place; stack, variables and heap live in the Pod's RAM area; its drawing frame in a second area.
 * This is a
 * development format: the full .kpod package of POD-05 (manifest, signature, WebAssembly)
 * is not built yet. */
#ifndef EMBRIN_POD_H
#define EMBRIN_POD_H

#include <stdint.h>

#define KPOD_MAGIC 0x444F504BU /* "KPOD" as little-endian bytes */
#define KPOD_HEADER_VERSION 2
#define KPOD_ARCH_ARMV7EM 1
#define KPOD_NAME_LEN 32
#define KPOD_ICON_SIDE 96 /* icon is KPOD_ICON_SIDE squared, RGB565 */
#define KPOD_ICON_BYTES (KPOD_ICON_SIDE * KPOD_ICON_SIDE * 2)

/* All fields little-endian; 80 bytes. */
typedef struct {
    uint32_t magic;
    uint16_t header_version;
    uint16_t arch;
    uint16_t api_major;
    uint16_t api_minor;
    uint32_t flash_addr;  /* address of this header; the code is linked for it */
    uint32_t image_size;  /* bytes in flash, header included */
    uint32_t icon_offset; /* from the header */
    uint32_t ram_addr;    /* start of the Pod's RAM; the stack is at the bottom */
    uint32_t ram_size;    /* stack + variables + heap */
    uint32_t stack_size;
    uint32_t heap_size;
    uint32_t entry;       /* entry address, Thumb bit set */
    uint32_t crc32;       /* CRC-32 of the image with this field as 0; set by kpod-pack */
    char name[KPOD_NAME_LEN];
} kpod_header_t;

_Static_assert(sizeof(kpod_header_t) == 80, "kpod header layout changed");

/* A .kpod file may carry, after its image_size bytes, the offsets of every address word, so
 * it can be moved to where there is room: magic, count, CRC-32 of the offsets, offsets. */
#define KPOD_RELOC_MAGIC 0x4F4C4552U /* "RELO" */

/* The power-of-two memory protection region that covers an image; at least one block. */
static inline uint32_t kpod_region(uint32_t image_size, uint32_t block)
{
    uint32_t region = block;
    while (region < image_size && region < 0x80000000U) {
        region *= 2U;
    }
    return region;
}

/* The flash kept for an image: whole blocks, and whole eighths of its region, which is what
 * the memory protection can fence exactly. */
static inline uint32_t kpod_span(uint32_t image_size, uint32_t block)
{
    const uint32_t eighth = kpod_region(image_size, block) / 8U;
    const uint32_t step = eighth > block ? eighth : block;
    return (image_size + step - 1U) / step * step;
}

/* True if an image may start "offset" bytes into the Pod area: on a whole eighth (or block),
 * and not across a multiple of its region, so that one region can fence it. */
static inline int kpod_placed_ok(uint32_t offset, uint32_t image_size, uint32_t block)
{
    const uint32_t region = kpod_region(image_size, block);
    const uint32_t eighth = region / 8U;
    const uint32_t step = eighth > block ? eighth : block;

    return offset % step == 0U && offset % region + kpod_span(image_size, block) <= region;
}

#endif
