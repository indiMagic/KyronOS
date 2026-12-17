/* Interrupt and fault handlers. */
#include "board.h"

void SysTick_Handler(void)
{
    HAL_IncTick();
}

void HardFault_Handler(void)  { board_panic(); }
void MemManage_Handler(void)  { board_panic(); }
void BusFault_Handler(void)   { board_panic(); }
void UsageFault_Handler(void) { board_panic(); }
