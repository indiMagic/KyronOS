/* Interrupt handlers that are not part of the Pod sandbox. */
#include "FreeRTOS.h"
#include "board.h"
#include "task.h"

void xPortSysTickHandler(void);

void SysTick_Handler(void)
{
    HAL_IncTick();
    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED) {
        xPortSysTickHandler();
    }
}
