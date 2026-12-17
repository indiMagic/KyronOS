#include "pod_image.h"

#include <stddef.h>
#include <string.h>

#include "kyron/kgate.h"

#define MIN_STACK 1024U

static uint32_t crc32_update(uint32_t crc, const uint8_t *data, uint32_t len)
{
    while (len--) {
        crc ^= *data++;
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1U)));
        }
    }
    return crc;
}

bool kpod_range_ok(uint32_t ptr, uint32_t len, uint32_t base, uint32_t size)
{
    return ptr >= base && len <= size && ptr - base <= size - len;
}

const char *kpod_check(const uint8_t *image, const kpod_limits_t *limits)
{
    kpod_header_t h;
    memcpy(&h, image, sizeof h);

    if (h.magic != KPOD_MAGIC || h.header_version != KPOD_HEADER_VERSION) {
        return "not a Pod image";
    }
    if (h.arch != limits->arch) {
        return "built for another CPU";
    }
    if (h.api_major != KG_API_MAJOR || h.api_minor > KG_API_MINOR) {
        return "needs another KGate version";
    }
    if (h.flash_addr != limits->flash_addr) {
        return "linked for another flash address";
    }
    if (h.image_size < sizeof h || h.image_size > limits->flash_size) {
        return "does not fit its flash place";
    }
    if (h.ram_addr != limits->ram_addr || h.ram_size > limits->ram_size) {
        return "does not fit the Pod RAM";
    }
    if (h.stack_size < MIN_STACK || (h.stack_size & 7U) != 0 || h.stack_size > h.ram_size ||
        h.heap_size > h.ram_size - h.stack_size) {
        return "bad stack or heap size";
    }
    if (!kpod_range_ok(h.icon_offset, KPOD_ICON_BYTES, sizeof h, h.image_size - sizeof h) ||
        (h.icon_offset & 1U) != 0) {
        return "bad icon";
    }
    if ((h.entry & 1U) == 0 ||
        !kpod_range_ok(h.entry & ~1U, 2, h.flash_addr + sizeof h, h.image_size - sizeof h)) {
        return "bad entry point";
    }
    if (h.name[KPOD_NAME_LEN - 1] != '\0') {
        return "bad name";
    }

    static const uint8_t zero[4];
    const uint32_t at = offsetof(kpod_header_t, crc32);
    uint32_t crc = crc32_update(0xFFFFFFFFU, image, at);
    crc = crc32_update(crc, zero, sizeof zero);
    crc = crc32_update(crc, image + at + 4, h.image_size - at - 4);
    return (crc ^ 0xFFFFFFFFU) == h.crc32 ? NULL : "checksum mismatch";
}
