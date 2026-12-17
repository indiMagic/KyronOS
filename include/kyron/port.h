/* Driver interface: what every port provides to the kernel. Versioned and append-only. */
#ifndef KYRON_PORT_H
#define KYRON_PORT_H

#include <stdint.h>

/* Writes one line to the system log. */
void port_log(const char *line);
/* Toggles the "system alive" indicator. */
void port_heartbeat(void);
/* Returns the memory that native Pods run in. */
void port_pod_memory(uint8_t **base, uint32_t *size);
/* Returns the KPOD_ARCH_* value this CPU runs. */
uint16_t port_pod_arch(void);
/* Tells the port which OS task must run sandboxed; NULL for none. */
void port_pod_task(const void *task);

#endif
