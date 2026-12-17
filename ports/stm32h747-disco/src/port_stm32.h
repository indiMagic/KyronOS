/* Port-internal start-up steps. */
#ifndef PORT_STM32_H
#define PORT_STM32_H

#include <stdbool.h>

bool port_sdram_init(void); /* starts the 32 MB SDRAM and checks the Pod slot */
void port_sandbox_init(void);
bool port_display_init(void);
bool port_touch_init(void);
void port_console_init(void);

#endif
