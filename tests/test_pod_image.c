/* Host test for kernel/pod_image.c.
 * gcc -std=c11 -Iinclude -Ikernel tests/test_pod_image.c kernel/pod_image.c -o test && ./test */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "kyron/kgate.h"
#include "pod_image.h"

#define SLOT 0xD0400000U

static union {
    kpod_header_t h;
    uint8_t bytes[256];
} image;

static uint32_t crc32(const uint8_t *p, uint32_t n)
{
    uint32_t crc = 0xFFFFFFFFU;
    while (n--) {
        crc ^= *p++;
        for (int i = 0; i < 8; i++) {
            crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1U)));
        }
    }
    return ~crc;
}

static void make(void)
{
    memset(&image, 0, sizeof image);
    image.h = (kpod_header_t){KPOD_MAGIC, 1, KPOD_ARCH_ARMV7EM, KG_API_MAJOR, KG_API_MINOR,
                              SLOT, 128, 128 + 2048, SLOT + 73, SLOT + 128 + 2048, 2048, 0, "T"};
}

static const char *check(void)
{
    image.h.crc32 = 0;
    image.h.crc32 = crc32(image.bytes, 128);
    return kpod_check(image.bytes, SLOT, 4096, KPOD_ARCH_ARMV7EM);
}

#define REJECTS(change) do { make(); change; assert(check() != NULL); } while (0)

int main(void)
{
    make();
    assert(check() == NULL);
    image.bytes[100] ^= 1; /* corrupt after the CRC was set */
    assert(kpod_check(image.bytes, SLOT, 4096, KPOD_ARCH_ARMV7EM) != NULL);

    REJECTS(image.h.magic = 0);
    REJECTS(image.h.arch = 9);
    REJECTS(image.h.api_minor = KG_API_MINOR + 1);
    REJECTS(image.h.load_addr = SLOT + 8);
    REJECTS(image.h.image_size = 10);
    REJECTS(image.h.mem_size = 8192);
    REJECTS(image.h.stack_size = 4096);
    REJECTS(image.h.stack_top = 0x20000000);
    REJECTS(image.h.entry = 0x24000001);
    REJECTS(image.h.entry = SLOT + 72);
    REJECTS(memset(image.h.name, 'x', sizeof image.h.name));

    assert(kpod_range_ok(SLOT, 4, SLOT, 16));
    assert(kpod_range_ok(SLOT + 12, 4, SLOT, 16));
    assert(!kpod_range_ok(SLOT + 13, 4, SLOT, 16));
    assert(!kpod_range_ok(SLOT - 1, 1, SLOT, 16));
    assert(!kpod_range_ok(SLOT + 8, 0xFFFFFFFFU, SLOT, 16));
    puts("pod_image: all tests passed");
    return 0;
}
