/* External QSPI flash (two MT25TL01G), memory mapped for reading and execution.
 * KyronOS writes only Pod places, and only ones that are blank or already hold a Pod. */
#include <stdio.h>
#include <string.h>

#include "kyron/pod.h"
#include "kyron/port.h"
#include "memmap.h"
#include "port_stm32.h"
#include "stm32h747i_discovery_qspi.h"

/* Starts the controller and resets the chips; fast double-edge reads or plain single-edge. */
static bool start(BSP_QSPI_Transfer_t rate)
{
    BSP_QSPI_Init_t init = {0};

    init.InterfaceMode = MT25TL01G_QPI_MODE;
    init.TransferRate = rate;
    init.DualFlashMode = MT25TL01G_DUALFLASH_ENABLE;
    return BSP_QSPI_Init(0, &init) == BSP_ERROR_NONE;
}

bool port_flash_init(void)
{
    return start(MT25TL01G_DTR_TRANSFER) && BSP_QSPI_EnableMemoryMappedMode(0) == BSP_ERROR_NONE;
}

static const uint8_t *place(uint32_t index)
{
    return (const uint8_t *)(POD_STORE_ADDR + index * POD_PLACE_SIZE);
}

/* Other data may live in this flash: never erase a place that is not ours. */
static bool may_write(uint32_t index)
{
    if (index >= POD_PLACE_COUNT) {
        return false;
    }
    const uint32_t *word = (const uint32_t *)(const void *)place(index);
    if (word[0] == KPOD_MAGIC) {
        return true;
    }
    for (uint32_t i = 0; i < POD_PLACE_SIZE / 4U; i++) {
        if (word[i] != 0xFFFFFFFFU) {
            return false;
        }
    }
    return true;
}

static bool ready(void)
{
    /* Polls both chips. A 128 KB erase can outlast one timeout. */
    for (int i = 0; i < 3; i++) {
        if (MT25TL01G_AutoPollingMemReady(&hqspi, MT25TL01G_QPI_MODE) == MT25TL01G_OK) {
            return true;
        }
    }
    return false;
}

/* Sets the flash clock (bus clock / (divider + 1)) and when incoming data is sampled. */
static bool timing(uint32_t divider, uint32_t shift)
{
    hqspi.Init.ClockPrescaler = divider;
    hqspi.Init.SampleShifting = shift;
    return HAL_QSPI_Init(&hqspi) == HAL_OK;
}

/* Erases the place and, if "image" is given, programs it. The caller has checked the place. */
static bool program(uint32_t index, const uint8_t *image, uint32_t size)
{
    const uint32_t address = POD_STORE_ADDR - QSPI_ADDR + index * POD_PLACE_SIZE;

    port_flash_window(false);
    /* 128 KB, a 64 KB sector in each of the two chips: exactly one place. */
    bool ok = BSP_QSPI_DisableMemoryMappedMode(0) == BSP_ERROR_NONE && timing(7U, QSPI_SAMPLE_SHIFTING_HALFCYCLE) &&
              BSP_QSPI_EraseBlock(0, address, BSP_QSPI_ERASE_128K) == BSP_ERROR_NONE && ready();
    if (ok && image != NULL) {
        ok = BSP_QSPI_Write(0, (uint8_t *)(uintptr_t)image, address, size) == BSP_ERROR_NONE &&
             ready();
    }
    if (!ok) {
        port_log("Flash: erase or write reported an error");
    }
    /* Back to the timing set at start-up for fast double-edge reads. */
    ok = timing(3U, QSPI_SAMPLE_SHIFTING_NONE) && BSP_QSPI_EnableMemoryMappedMode(0) == BSP_ERROR_NONE && ok;
    port_flash_window(true);
    return ok;
}

bool port_pod_store_erase(uint32_t index)
{
    return may_write(index) && program(index, NULL, 0);
}

bool port_pod_store_write(uint32_t index, const uint8_t *image, uint32_t size)
{
    if (size > POD_PLACE_SIZE || !may_write(index)) {
        return false;
    }
    if (program(index, image, size) && memcmp(place(index), image, size) == 0) {
        return true;
    }
    uint32_t first = 0, wrong = 0;
    for (uint32_t i = size; i-- > 0;) {
        if (place(index)[i] != image[i]) {
            first = i;
            wrong++;
        }
    }
    char line[96];
    snprintf(line, sizeof line, "Flash: %lu of %lu bytes differ, first at %lu (%02X, want %02X)",
             (unsigned long)wrong, (unsigned long)size, (unsigned long)first, place(index)[first],
             image[first]);
    port_log(line);
    (void)program(index, NULL, 0); /* leave a blank place, not half a Pod */
    return false;
}
