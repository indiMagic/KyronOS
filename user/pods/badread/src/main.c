/* Sandbox test: reads kernel memory and must be stopped (NFR-08). */
#include "embrin/kgate.h"

int pod_main(void)
{
    static const char text[] = "Trying to read kernel memory";
    (void)kg_log(text, sizeof text - 1);
    volatile const uint32_t *kernel = (const uint32_t *)0x24000000;
    return (int)*kernel; /* faults here */
}
