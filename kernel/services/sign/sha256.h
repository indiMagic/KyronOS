/* SHA-256 (FIPS 180-4) of one block of memory. */
#ifndef EMBRIN_SHA256_H
#define EMBRIN_SHA256_H

#include <stdint.h>

#define SHA256_BYTES 32U

/* Writes the 32-byte hash of data to out. */
void sha256(const uint8_t *data, uint32_t len, uint8_t out[SHA256_BYTES]);

#endif
