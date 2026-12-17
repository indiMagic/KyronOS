#include "sign.h"

#include <string.h>

#include "sha256.h"
#include "uECC.h"

const char *kpod_verify(const uint8_t *file, uint32_t file_size, uint32_t *signed_size)
{
    uint8_t hash[SHA256_BYTES], signature[64];
    uint32_t magic;

    if (file_size <= KPOD_SIGN_BYTES) {
        return "not signed";
    }
    const uint32_t size = file_size - KPOD_SIGN_BYTES;
    memcpy(&magic, file + size, sizeof magic);
    if (magic != KPOD_SIGN_MAGIC) {
        return "not signed";
    }
    memcpy(signature, file + size + sizeof magic, sizeof signature);
    sha256(file, size, hash);
    if (!uECC_verify(kpod_public_key, hash, sizeof hash, signature, uECC_secp256r1())) {
        return "signature does not match";
    }
    *signed_size = size;
    return NULL;
}
