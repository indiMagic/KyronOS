/* STM32H747I-DISCO board support for M0: clock, LEDs and the ST-LINK serial log. */
#ifndef BOARD_H
#define BOARD_H

#include <stdbool.h>

#include "stm32h7xx_hal.h"

/* LD1 (green) and LD3 (red) on port I; the LEDs are active low. */
#define BOARD_LED_PORT   GPIOI
#define BOARD_LED_GREEN  GPIO_PIN_12
#define BOARD_LED_RED    GPIO_PIN_14

bool board_clock_init(void);              /* 400 MHz from the 25 MHz HSE; false keeps the reset clock */
void board_led_init(void);
void board_uart_init(void);               /* USART1, 115200 8N1, ST-LINK virtual COM port */
void board_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
_Noreturn void board_panic(void);         /* red LED on, stays debuggable */

#endif
