/* Header at the start of a native Pod image in external flash. Code and icon stay in flash
 * and execute in place; stack, variables and heap live in the Pod's RAM area; its drawing frame in a second area.
 * This is a
 * development format: the full .kpod package of POD-05 (manifest, signature, WebAssembly)
 * is not built yet. */
#ifndef KYRON_POD_H
#define KYRON_POD_H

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

#endif
