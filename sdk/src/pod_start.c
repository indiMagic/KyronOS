/* Pod header, entry point and heap. */
#include <errno.h>
#include <string.h>
#include <sys/types.h>

#include "kyron/kgate.h"
#include "kyron/pod.h"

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
