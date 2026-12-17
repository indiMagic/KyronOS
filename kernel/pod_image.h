/* Checks on Pod images and Pod pointers. Plain C, tested on the PC. */
#ifndef KYRON_POD_IMAGE_H
#define KYRON_POD_IMAGE_H

#include <stdbool.h>
#include <stdint.h>

#include "kyron/pod.h"

typedef struct {
    uint32_t flash_addr; /* where the image is, and must have been linked for */
    uint32_t flash_size; /* room in that place */
    uint32_t ram_addr;   /* Pod RAM area */
    uint32_t ram_size;
    uint16_t arch;
} kpod_limits_t;

/* Returns NULL if the image may run, else the reason it may not. image points at its
 * contents, which on the device is the same as limits->flash_addr. */
const char *kpod_check(const uint8_t *image, const kpod_limits_t *limits);

/* True if [ptr, ptr + len) lies inside [base, base + size) (GATE-04). */
bool kpod_range_ok(uint32_t ptr, uint32_t len, uint32_t base, uint32_t size);

#endif
