/* Sources Pods can be installed from: the microSD slot and a USB drive on CN1. */
#include "embrin/port.h"
#include "port_stm32.h"
#include "stm32h747i_discovery_sd.h"
#include "usb.h"

#define MEDIA_SD 0U
#define TIMEOUT_MS 1000U

uint32_t port_media_count(void)
{
    return 2U;
}

const char *port_media_name(uint32_t media)
{
    return media == MEDIA_SD ? "SD card" : "USB drive";
}

const char *port_media_open(uint32_t media)
{
    static bool started;

    if (!port_media_enabled(media)) {
        return "Switched off in embrin.cfg";
    }
    if (media != MEDIA_SD) {
        return usb_open();
    }
    if (started) {
        (void)BSP_SD_DeInit(0); /* the card may have been changed */
        started = false;
    }
    int32_t result = BSP_SD_Init(0);
    started = result == BSP_ERROR_NONE;
    if (started) {
        /* The card's clock waits when the processor is late, instead of losing bytes. */
        SDMMC1->CLKCR |= SDMMC_CLKCR_HWFC_EN;
    }
    if (BSP_SD_IsDetected(0) != (int32_t)SD_PRESENT) {
        return "No SD card in the slot";
    }
    return started ? NULL : "The SD card did not answer";
}

bool port_media_read(uint32_t media, uint32_t sector, uint8_t *buffer)
{
    static uint32_t aligned[512 / 4];

    if (media != MEDIA_SD) {
        return usb_read(sector, buffer);
    }
    if (BSP_SD_ReadBlocks(0, aligned, sector, 1) != BSP_ERROR_NONE) {
        return false;
    }
    const uint32_t start = HAL_GetTick();
    while (BSP_SD_GetCardState(0) != SD_TRANSFER_OK) {
        if (HAL_GetTick() - start > TIMEOUT_MS) {
            return false;
        }
    }
    const uint8_t *from = (const uint8_t *)aligned;
    for (uint32_t i = 0; i < 512U; i++) {
        buffer[i] = from[i];
    }
    return true;
}

void port_media_close(uint32_t media)
{
    if (media != MEDIA_SD) {
        usb_close();
    }
}

bool port_media_read_many(uint32_t media, uint32_t sector, uint8_t *buffer, uint32_t count)
{
    if (media != MEDIA_SD) {
        return usb_read_many(sector, buffer, count);
    }
    /* The driver moves single bytes, so the buffer may be anywhere. */
    if (BSP_SD_ReadBlocks(0, (uint32_t *)(void *)buffer, sector, count) != BSP_ERROR_NONE) {
        return false;
    }
    const uint32_t start = HAL_GetTick();
    while (BSP_SD_GetCardState(0) != SD_TRANSFER_OK) {
        if (HAL_GetTick() - start > TIMEOUT_MS) {
            return false;
        }
    }
    return true;
}
