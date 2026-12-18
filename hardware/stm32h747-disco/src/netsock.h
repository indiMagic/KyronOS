/* TCP sockets, name lookup and the clock for Pods, on top of lwIP. Only the network task calls
 * lwIP, so a Pod's request is handed to that task through a mailbox and done without waiting:
 * the Pod does its own waiting. All state lives in one block inside ETH_RAM. */
#ifndef NETSOCK_H
#define NETSOCK_H

#include <stdbool.h>
#include <stdint.h>

#include "lwip/ip_addr.h"

#define SOCKS 3U
#define SOCK_HOST_MAX 64U

struct tcp_pcb;
struct pbuf;

typedef struct {
    struct tcp_pcb *pcb;
    struct pbuf *rx; /* received and not yet read */
    uint8_t state;   /* PORT_SOCK_STATE_* */
    bool used;
    uint16_t port;
    ip_addr_t addr;
    char host[SOCK_HOST_MAX];
} netsock_t;

typedef struct {
    netsock_t socks[SOCKS];
    /* The Pod's request, filled by port_sock and answered by the network task. */
    volatile uint32_t pending;
    uint32_t op, len, arg;
    int32_t handle;
    void *buf;
    volatile int32_t result;
    /* Clock */
    struct udp_pcb *ntp;
    uint32_t ntp_unix; /* seconds since 1970 when it was set; 0: not yet */
    uint32_t ntp_at_ms;
    uint32_t ntp_next_ms;
    uint8_t ntp_step; /* 0 idle, 1 resolving, 2 asked */
    ip_addr_t ntp_server;
} netsock_memory_t;

/* Called by the network task once an address is known, and on every pass of its loop. */
void netsock_address_ready(netsock_memory_t *m);
void netsock_poll(netsock_memory_t *m);
void netsock_set(netsock_memory_t *m);

#endif
