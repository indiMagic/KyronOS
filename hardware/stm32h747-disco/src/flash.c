/* External QSPI flash (two MT25TL01G), memory mapped for reading and execution.
 * EmbrinOS writes only the Pod area, there only blank blocks and blocks holding a Pod, and
 * the file area (memmap.h). */
#include <string.h>

#include "embrin/pod.h"
#include "embrin/port.h"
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

static void set_ready(bool ok);

bool port_flash_init(void)
{
    const bool ok = start(MT25TL01G_DTR_TRANSFER) &&
                    BSP_QSPI_EnableMemoryMappedMode(0) == BSP_ERROR_NONE;
    set_ready(ok);
    return ok;
}

static const uint8_t *place(uint32_t index)
{
    return (const uint8_t *)(POD_STORE_ADDR + index * POD_PLACE_SIZE);
}

static bool blank(uint32_t index)
{
    const uint32_t *word = (const uint32_t *)(const void *)place(index);
    for (uint32_t i = 0; i < POD_PLACE_SIZE / 4U; i++) {
        if (word[i] != 0xFFFFFFFFU) {
            return false;
        }
    }
    return true;
}

static uint32_t blocks_for(uint32_t bytes)
{
    return (bytes + POD_PLACE_SIZE - 1U) / POD_PLACE_SIZE;
}

/* Blocks holding the Pod that starts at "index", or 0 if none starts there. */
static uint32_t pod_blocks(uint32_t index)
{
    kpod_header_t h;

    memcpy(&h, place(index), sizeof h);
    if (h.magic != KPOD_MAGIC) {
        return 0;
    }
    if (h.flash_addr != (uint32_t)(uintptr_t)place(index) || h.image_size < sizeof h ||
        h.image_size > (POD_PLACE_COUNT - index) * POD_PLACE_SIZE) {
        return 1; /* a damaged Pod holds its first block */
    }
    return blocks_for(kpod_stored_size(place(index), (POD_PLACE_COUNT - index) * POD_PLACE_SIZE));
}

/* Other data may live in this flash: only blank blocks and the Pod's own may be erased. */
static bool may_write(uint32_t index, uint32_t blocks)
{
    if (index >= POD_PLACE_COUNT || blocks > POD_PLACE_COUNT - index) {
        return false;
    }
    for (uint32_t i = pod_blocks(index); i < blocks; i++) {
        if (!blank(index + i)) {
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

/* Leaves memory-mapped mode to erase or write; nothing can be read from the flash meanwhile. */
static bool begin_write(void)
{
    port_flash_window(false);
    return BSP_QSPI_DisableMemoryMappedMode(0) == BSP_ERROR_NONE &&
           timing(7U, QSPI_SAMPLE_SHIFTING_HALFCYCLE);
}

/* Back to the timing set at start-up for fast double-edge reads. */
static bool end_write(bool ok)
{
    if (!ok) {
        port_log("Flash: erase or write reported an error");
    }
    ok = timing(3U, QSPI_SAMPLE_SHIFTING_NONE) &&
         BSP_QSPI_EnableMemoryMappedMode(0) == BSP_ERROR_NONE && ok;
    port_flash_window(true);
    return ok;
}

/* Erases blocks and, if "image" is given, programs it. The caller has checked the blocks. */
static bool program(uint32_t index, uint32_t blocks, const uint8_t *image, uint32_t size)
{
    const uint32_t address = POD_STORE_ADDR - QSPI_ADDR + index * POD_PLACE_SIZE;

    bool ok = begin_write();
    /* Last block first: the header goes last, so a cut-off removal can be repeated. */
    for (uint32_t i = blocks; ok && i-- > 0;) {
        /* 128 KB, a 64 KB sector in each of the two chips: exactly one block. */
        ok = BSP_QSPI_EraseBlock(0, address + i * POD_PLACE_SIZE, BSP_QSPI_ERASE_128K) ==
                 BSP_ERROR_NONE && ready();
    }
    if (ok && image != NULL) {
        ok = BSP_QSPI_Write(0, (uint8_t *)(uintptr_t)image, address, size) == BSP_ERROR_NONE &&
             ready();
    }
    return end_write(ok);
}

bool port_pod_store_erase(uint32_t index)
{
    const uint32_t blocks = index < POD_PLACE_COUNT ? pod_blocks(index) : 0U;
    return blocks != 0 && program(index, blocks, NULL, 0);
}

bool port_pod_store_write(uint32_t index, const uint8_t *image, uint32_t size)
{
    if (size == 0 || index >= POD_PLACE_COUNT || size > POD_PLACE_COUNT * POD_PLACE_SIZE) {
        return false;
    }
    const uint32_t blocks = blocks_for(size);
    const uint32_t old = pod_blocks(index);
    const uint32_t erase = old > blocks ? old : blocks; /* a longer old Pod goes entirely */
    if (!may_write(index, erase)) {
        return false;
    }
    if (program(index, erase, image, size) && memcmp(place(index), image, size) == 0) {
        return true;
    }
    port_log("Flash: what was read back differs");
    (void)program(index, blocks, NULL, 0); /* leave blank blocks, not half a Pod */
    return false;
}

static bool flash_ok;

static void set_ready(bool ok)
{
    flash_ok = ok;
}

/* True if [offset, offset + size) lies in one block of the file area. */
static bool in_files(uint32_t block, uint32_t offset, uint32_t size)
{
    return flash_ok && block < FS_BLOCKS && offset <= FS_BLOCK_SIZE &&
           size <= FS_BLOCK_SIZE - offset;
}

uint32_t port_fs_blocks(uint32_t *block_size)
{
    *block_size = FS_BLOCK_SIZE;
    return flash_ok ? FS_BLOCKS : 0U;
}

bool port_fs_read(uint32_t block, uint32_t offset, void *buffer, uint32_t size)
{
    if (!in_files(block, offset, size)) {
        return false;
    }
    memcpy(buffer, (const uint8_t *)(FS_ADDR + block * FS_BLOCK_SIZE + offset), size);
    return true;
}

bool port_fs_program(uint32_t block, uint32_t offset, const void *data, uint32_t size)
{
    if (!in_files(block, offset, size) || size == 0) {
        return false;
    }
    const uint32_t address = FS_ADDR - QSPI_ADDR + block * FS_BLOCK_SIZE + offset;
    const bool ok = begin_write() &&
                    BSP_QSPI_Write(0, (uint8_t *)(uintptr_t)data, address, size) == BSP_ERROR_NONE &&
                    ready();
    return end_write(ok);
}

bool port_fs_erase(uint32_t block)
{
    if (!in_files(block, 0, 0)) {
        return false;
    }
    const uint32_t address = FS_ADDR - QSPI_ADDR + block * FS_BLOCK_SIZE;
    const bool ok = begin_write() &&
                    BSP_QSPI_EraseBlock(0, address, BSP_QSPI_ERASE_8K) == BSP_ERROR_NONE && ready();
    return end_write(ok);
}

uint32_t port_flash_blocks(void)
{
    return flash_ok ? QSPI_SIZE / POD_PLACE_SIZE : 0U;
}

bool port_flash_erase_block(uint32_t index)
{
    if (index >= port_flash_blocks()) {
        return false;
    }
    const uint32_t *word = (const uint32_t *)(QSPI_ADDR + index * POD_PLACE_SIZE);
    uint32_t i = 0;
    while (i < POD_PLACE_SIZE / 4U && word[i] == 0xFFFFFFFFU) {
        i++;
    }
    if (i == POD_PLACE_SIZE / 4U) {
        return true;
    }
    const bool ok = begin_write() &&
                    BSP_QSPI_EraseBlock(0, index * POD_PLACE_SIZE, BSP_QSPI_ERASE_128K) ==
                        BSP_ERROR_NONE && ready();
    return end_write(ok);
}
