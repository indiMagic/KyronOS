/* Checks on Pod images and Pod pointers. Plain C, tested on the PC. */
#ifndef KYRON_POD_IMAGE_H
#define KYRON_POD_IMAGE_H

#include <stdbool.h>
#include <stdint.h>

#include "kyron/pod.h"

/* Returns NULL if the image in the slot may run, else the reason it may not.
 * image points at the image's contents; slot_addr is the address the Pod sees. */
const char *kpod_check(const uint8_t *image, uint32_t slot_addr, uint32_t slot_size, uint16_t arch);

/* True if [ptr, ptr + len) lies inside [base, base + size) (GATE-04). */
bool kpod_range_ok(uint32_t ptr, uint32_t len, uint32_t base, uint32_t size);

#endif
