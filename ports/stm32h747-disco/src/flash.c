/* External QSPI flash (two MT25TL01G), memory mapped for reading and execution.
 * KyronOS does not write it; Pods are installed with install-pod.ps1. */
#include "memmap.h"
#include "port_stm32.h"
#include "stm32h747i_discovery_qspi.h"

bool port_flash_init(void)
{
    BSP_QSPI_Init_t init = {0};

    init.InterfaceMode = MT25TL01G_QPI_MODE;
    init.TransferRate = MT25TL01G_DTR_TRANSFER;
    init.DualFlashMode = MT25TL01G_DUALFLASH_ENABLE;
    return BSP_QSPI_Init(0, &init) == BSP_ERROR_NONE &&
           BSP_QSPI_EnableMemoryMappedMode(0) == BSP_ERROR_NONE;
}
