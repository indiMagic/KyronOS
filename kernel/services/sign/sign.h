/* Checks that a .kpod file was signed with the private key that belongs to this system (POD-05).
 * A signed file is: the image, its relocation table if any, then "SIG1" and an ECDSA P-256
 * signature (r then s) of the SHA-256 of everything before. Plain C, tested on the PC. */
#ifndef EMBRIN_SIGN_H
#define EMBRIN_SIGN_H

#include <stdint.h>

#define KPOD_SIGN_MAGIC 0x31474953U /* "SIG1" as little-endian bytes */
#define KPOD_SIGN_BYTES 68U         /* magic and signature */

/* The public key, X then Y; written by tools/kpod-sign.py. */
extern const uint8_t kpod_public_key[64];

/* Returns NULL and sets *signed_size to the length without the signature, or why the file may
 * not be installed. */
const char *kpod_verify(const uint8_t *file, uint32_t file_size, uint32_t *signed_size);

#endif
