/* USB flash drive, for media.c. */
#ifndef PORT_USB_H
#define PORT_USB_H

#include <stdbool.h>
#include <stdint.h>

/* Starts the port and waits for a drive; returns NULL, or why it cannot be used. */
const char *usb_open(void);
/* Reads one 512-byte sector of the opened drive. */
bool usb_read(uint32_t sector, uint8_t *buffer);
bool usb_read_many(uint32_t sector, uint8_t *buffer, uint32_t count);
/* Stops the port. */
void usb_close(void);

#endif
