/* Header at the start of a native Pod image. This is a development format: the full
 * .kpod package of POD-05 (manifest, signature, icon, WebAssembly) is not built yet. */
#ifndef KYRON_POD_H
#define KYRON_POD_H

#include <stdint.h>

#define KPOD_MAGIC 0x444F504BU /* "KPOD" as little-endian bytes */
#define KPOD_HEADER_VERSION 1
#define KPOD_ARCH_ARMV7EM 1
#define KPOD_NAME_LEN 32

/* All fields little-endian; 72 bytes, followed directly by the code. */
typedef struct {
    uint32_t magic;
    uint16_t header_version;
    uint16_t arch;
    uint16_t api_major;
    uint16_t api_minor;
    uint32_t load_addr;  /* address the image is linked for */
    uint32_t image_size; /* bytes to copy, header included */
    uint32_t mem_size;   /* image + bss + stack, from load_addr */
    uint32_t entry;      /* entry address, Thumb bit set */
    uint32_t stack_top;  /* initial stack pointer */
    uint32_t stack_size;
    uint32_t crc32;      /* CRC-32 of the image with this field as 0; set by kpod-pack */
    char name[KPOD_NAME_LEN];
} kpod_header_t;

_Static_assert(sizeof(kpod_header_t) == 72, "kpod header layout changed");

#endif
