#include <stdint.h>

#include "memmap.h"
#include "port_stm32.h"
#include "stm32h747i_discovery_sdram.h"

static bool check(uint32_t seed)
{
    volatile uint32_t *slot = (volatile uint32_t *)POD_FRAME_ADDR;
    const uint32_t words = POD_FRAME_SIZE / 4U;

    for (uint32_t i = 0; i < words; i++) {
        slot[i] = i ^ seed;
    }
    for (uint32_t i = 0; i < words; i++) {
        if (slot[i] != (i ^ seed)) {
            return false;
        }
    }
    return true;
}

bool port_sdram_init(void)
{
    return BSP_SDRAM_Init(0) == BSP_ERROR_NONE && check(0xA5A5A5A5U) && check(0x5A5A5A5AU);
}
