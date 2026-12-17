/* Pod header and entry point. */
#include <string.h>

#include "kyron/kgate.h"
#include "kyron/pod.h"

/* Provided by pod.ld; only their addresses are meaningful. */
extern char __pod_load_addr[], __pod_image_size[], __pod_mem_size[];
extern char __pod_stack_top[], __pod_stack_size[];
extern char __bss_start__[], __bss_end__[];

int pod_main(void);
_Noreturn void pod_start(void);

__attribute__((section(".pod_header"), used))
const kpod_header_t pod_header = {
    .magic = KPOD_MAGIC,
    .header_version = KPOD_HEADER_VERSION,
    .arch = KPOD_ARCH_ARMV7EM,
    .api_major = KG_API_MAJOR,
    .api_minor = KG_API_MINOR,
    .load_addr = (uint32_t)__pod_load_addr,
    .image_size = (uint32_t)__pod_image_size,
    .mem_size = (uint32_t)__pod_mem_size,
    .entry = (uint32_t)pod_start,
    .stack_top = (uint32_t)__pod_stack_top,
    .stack_size = (uint32_t)__pod_stack_size,
    .crc32 = 0,
    .name = POD_NAME,
};

_Noreturn void pod_start(void)
{
    memset(__bss_start__, 0, (size_t)(__bss_end__ - __bss_start__));
    kg_exit(pod_main());
}
