/* STM32H747I-DISCO start-up: clock, log, SDRAM and sandbox, then the kernel. Runs from RAM. */
#include "board.h"
#include "kyron/kernel.h"
#include "port_stm32.h"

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
    board_log("KyronOS - STM32H747I-DISCO - built %s %s", __DATE__, __TIME__);
    board_log("Running from RAM; flash is not modified");
    board_log("CPU %lu MHz%s", (unsigned long)(HAL_RCC_GetSysClockFreq() / 1000000U),
              pll_ok ? "" : " (WARNING: PLL setup failed)");

    if (!port_sdram_init()) {
        board_log("SDRAM failed");
        board_panic();
    }
    board_log("SDRAM ok");
    port_sandbox_init();
    bool flash_ok = port_flash_init();
    port_set_flash(flash_ok);
    board_log(flash_ok ? "QSPI flash mapped" : "WARNING: QSPI flash failed; no Pods");
    if (!port_display_init()) {
        board_log("Display failed");
        board_panic();
    }
    if (!port_touch_init()) {
        board_log("WARNING: touch controller not found");
    }
    port_console_init();
    kernel_start();
}
