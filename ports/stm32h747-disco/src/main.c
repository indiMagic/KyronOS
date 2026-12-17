/* M0: blink LD1 and write a log to the ST-LINK virtual COM port. Runs from RAM. */
#include "board.h"

extern uint32_t g_pfnVectors[]; /* vector table in the startup file */

int main(void)
{
    SCB->VTOR = (uint32_t)g_pfnVectors;
    __DSB();
    __enable_irq();

    HAL_Init();
    bool pll_ok = board_clock_init();
    board_led_init();
    board_uart_init();

    board_log(" ");
    board_log("KyronOS M0 - STM32H747I-DISCO - built %s %s", __DATE__, __TIME__);
    board_log("Running from RAM; flash is not modified");
    board_log("CPU %lu MHz%s", (unsigned long)(HAL_RCC_GetSysClockFreq() / 1000000U),
              pll_ok ? "" : " (WARNING: PLL setup failed)");

    for (uint32_t beat = 0;; beat++) {
        HAL_GPIO_TogglePin(BOARD_LED_PORT, BOARD_LED_GREEN);
        if (beat % 2U == 0U) {
            board_log("alive %lu s", (unsigned long)(HAL_GetTick() / 1000U));
        }
        HAL_Delay(500);
    }
}
