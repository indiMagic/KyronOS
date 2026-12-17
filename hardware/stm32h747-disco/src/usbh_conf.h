/* Settings of ST's USB Host library: one mass storage device, no operating system, no log. */
#ifndef USBH_CONF_H
#define USBH_CONF_H

#include <stdio.h>
#include <string.h>

#include "stm32h7xx_hal.h"

#define USBH_MAX_NUM_ENDPOINTS 2U
#define USBH_MAX_NUM_INTERFACES 2U
#define USBH_MAX_NUM_CONFIGURATION 1U
#define USBH_MAX_NUM_SUPPORTED_CLASS 1U
#define USBH_KEEP_CFG_DESCRIPTOR 0U
#define USBH_MAX_SIZE_CONFIGURATION 0x200U
#define USBH_MAX_DATA_BUFFER 0x200U
#define USBH_DEBUG_LEVEL 0U
#define USBH_USE_OS 0U

/* The library allocates only the mass storage state; it gets a fixed buffer, no heap. */
void *usbh_static_alloc(size_t size);
#define USBH_malloc usbh_static_alloc
#define USBH_free(p) ((void)(p))
#define USBH_memset memset
#define USBH_memcpy memcpy

#define USBH_UsrLog(...) do { } while (0)
#define USBH_ErrLog(...) do { } while (0)
#define USBH_DbgLog(...) do { } while (0)

#endif
