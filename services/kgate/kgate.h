/* KGate dispatcher: checks and carries out a Pod's system call. */
#ifndef KYRON_KGATE_SERVICE_H
#define KYRON_KGATE_SERVICE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    const char *name;    /* kernel copy of the Pod's name */
    const uint8_t *base; /* the Pod's memory */
    uint32_t addr;
    uint32_t size;
} kgate_pod_t;

/* Returns false if the Pod has ended; *result is the value handed back to it. */
bool kgate_call(const kgate_pod_t *pod, uint32_t number, uint32_t a0, uint32_t a1, uint32_t *result);

#endif
