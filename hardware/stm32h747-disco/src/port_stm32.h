/* Port-internal start-up steps. */
#ifndef PORT_STM32_H
#define PORT_STM32_H

#include <stdbool.h>
#include <stdint.h>

bool port_sdram_init(void); /* starts the 32 MB SDRAM and checks the Pod RAM */
bool port_flash_init(void); /* maps the QSPI flash for reading and execution */
void port_set_flash(bool ok);
void port_sandbox_init(void);
bool port_display_init(void);
bool port_touch_init(void);
void port_console_init(void);

/* Shuts or opens the mapped flash window while the flash is being written. */
void port_flash_window(bool open);

/* Whether embrin.cfg leaves a sensor or an install source switched on. */
bool port_sensor_enabled(uint32_t id);
bool port_media_enabled(uint32_t media);
bool port_audio_enabled(void);

#endif
