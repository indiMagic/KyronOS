/* Pod header, entry point and heap. */
#include <errno.h>
#include <string.h>
#include <sys/types.h>

#include "embrin/kgate.h"
#include "embrin/pod.h"

/* Provided by pod.ld; only their addresses are meaningful. */
extern char __pod_flash_addr[], __pod_image_size[], __pod_ram_addr[], __pod_ram_size[];
extern char __pod_stack_size[], __pod_heap_size[];
extern char __data_load[], __data_start[], __data_end[], __bss_start__[], __bss_end__[];
extern char __heap_start[], __heap_end[];
extern const uint16_t pod_icon[];
extern char __pod_icon_offset[];

int pod_main(void);
_Noreturn void pod_start(void);

__attribute__((section(".pod_header"), used))
const kpod_header_t pod_header = {
    .magic = KPOD_MAGIC,
    .header_version = KPOD_HEADER_VERSION,
    .arch = KPOD_ARCH_ARMV7EM,
    .api_major = KG_API_MAJOR,
    .api_minor = KG_API_MINOR,
    .flash_addr = (uint32_t)__pod_flash_addr,
    .image_size = (uint32_t)__pod_image_size,
    .icon_offset = (uint32_t)__pod_icon_offset,
    .ram_addr = (uint32_t)__pod_ram_addr,
    .ram_size = (uint32_t)__pod_ram_size,
    .stack_size = (uint32_t)__pod_stack_size,
    .heap_size = (uint32_t)__pod_heap_size,
    .entry = (uint32_t)pod_start,
    .crc32 = 0,
    .name = POD_NAME,
};

/* Gives malloc the Pod's own heap. */
void *_sbrk(ptrdiff_t increment)
{
    static char *brk = __heap_start;
    char *previous = brk;

    if (increment > __heap_end - brk || increment < __heap_start - brk) {
        errno = ENOMEM;
        return (void *)-1;
    }
    brk += increment;
    return previous;
}

_Noreturn void pod_start(void)
{
    memcpy(__data_start, __data_load, (size_t)(__data_end - __data_start));
    memset(__bss_start__, 0, (size_t)(__bss_end__ - __bss_start__));
    kg_exit(pod_main());
}

/* The small C library copies one byte at a time, far too slow for pictures: this replaces it
 * with word copies (the processor allows them at any address in ordinary memory). */
typedef uint32_t __attribute__((aligned(1), may_alias)) any_word_t;

__attribute__((optimize("no-tree-loop-distribute-patterns"))) void *memcpy(void *to, const void *from,
                                                                        size_t n)
{
    uint8_t *d = to;
    const uint8_t *s = from;

    while (n > 0 && ((uintptr_t)d & 3U) != 0) {
        *d++ = *s++;
        n--;
    }
    for (; n >= 16U; n -= 16U, d += 16, s += 16) {
        const uint32_t a = ((const any_word_t *)s)[0], b = ((const any_word_t *)s)[1];
        const uint32_t c = ((const any_word_t *)s)[2], e = ((const any_word_t *)s)[3];
        ((uint32_t *)(void *)d)[0] = a;
        ((uint32_t *)(void *)d)[1] = b;
        ((uint32_t *)(void *)d)[2] = c;
        ((uint32_t *)(void *)d)[3] = e;
    }
    while (n-- > 0) {
        *d++ = *s++;
    }
    return to;
}
