/* TCP sockets, name lookup and the clock for Pods. See netsock.h. */
#include "netsock.h"

#include <string.h>

#include "board.h"
#include "embrin/port.h"
#include "lwip/dns.h"
#include "lwip/pbuf.h"
#include "lwip/tcp.h"
#include "lwip/udp.h"
#include "os.h"

#define NTP_PORT 123U
#define NTP_UNIX_OFFSET 2208988800UL /* seconds from 1900 to 1970 */
#define NTP_TIMEOUT_MS 5000U
#define NTP_REFRESH_MS 3600000U
#define REQUEST_WAIT_MS 1000U

static netsock_memory_t *mem; /* NULL while the driver is off */

/* ---- Sockets (network task only) ---- */

static void sock_free(netsock_t *s)
{
    if (s->pcb != NULL) {
        tcp_arg(s->pcb, NULL);
        tcp_recv(s->pcb, NULL);
        tcp_err(s->pcb, NULL);
        tcp_sent(s->pcb, NULL);
        if (tcp_close(s->pcb) != ERR_OK) {
            tcp_abort(s->pcb);
        }
    }
    if (s->rx != NULL) {
        pbuf_free(s->rx);
    }
    memset(s, 0, sizeof *s);
}

static err_t on_receive(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err)
{
    netsock_t *s = arg;

    (void)pcb;
    (void)err;
    if (p == NULL) { /* the other side closed */
        s->state = PORT_SOCK_CLOSED;
        return ERR_OK;
    }
    if (s->rx == NULL) {
        s->rx = p;
    } else {
        pbuf_cat(s->rx, p);
    }
    return ERR_OK;
}

static void on_error(void *arg, err_t err)
{
    netsock_t *s = arg;

    (void)err;
    s->pcb = NULL; /* lwIP has freed it already */
    if (s->state != PORT_SOCK_CLOSED) {
        s->state = PORT_SOCK_FAILED;
    }
}

static err_t on_connected(void *arg, struct tcp_pcb *pcb, err_t err)
{
    netsock_t *s = arg;

    (void)pcb;
    s->state = err == ERR_OK ? PORT_SOCK_CONNECTED : PORT_SOCK_FAILED;
    board_log("Socket %s:%u %s", s->host, (unsigned)s->port, err == ERR_OK ? "connected" : "failed");
    return ERR_OK;
}

static void sock_connect(netsock_t *s)
{
    s->pcb = tcp_new();
    if (s->pcb == NULL) {
        s->state = PORT_SOCK_FAILED;
        return;
    }
    tcp_arg(s->pcb, s);
    tcp_recv(s->pcb, on_receive);
    tcp_err(s->pcb, on_error);
    if (tcp_connect(s->pcb, &s->addr, s->port, on_connected) != ERR_OK) {
        tcp_abort(s->pcb);
        s->pcb = NULL;
        s->state = PORT_SOCK_FAILED;
    }
}

static void on_resolved(const char *name, const ip_addr_t *address, void *arg)
{
    netsock_t *s = arg;

    (void)name;
    if (!s->used || s->state != PORT_SOCK_CONNECTING) {
        return;
    }
    if (address == NULL) {
        s->state = PORT_SOCK_FAILED;
        board_log("Name lookup failed: %s", s->host);
        return;
    }
    s->addr = *address;
    sock_connect(s);
}

/* Starts a connection to the host text in "text" (a name or dotted address). */
static int32_t sock_open(netsock_memory_t *m, const char *text, uint32_t length, uint32_t port)
{
    if (length == 0 || length >= SOCK_HOST_MAX || port == 0 || port > 65535U) {
        return PORT_SOCK_ERR;
    }
    for (uint32_t i = 0; i < SOCKS; i++) {
        netsock_t *s = &m->socks[i];
        if (s->used) {
            continue;
        }
        memset(s, 0, sizeof *s);
        memcpy(s->host, text, length);
        s->used = true;
        s->port = (uint16_t)port;
        s->state = PORT_SOCK_CONNECTING;
        const err_t r = dns_gethostbyname(s->host, &s->addr, on_resolved, s);
        if (r == ERR_OK) {
            sock_connect(s);
        } else if (r != ERR_INPROGRESS) {
            s->state = PORT_SOCK_FAILED;
        }
        return (int32_t)i;
    }
    return PORT_SOCK_ERR;
}

static int32_t sock_send(netsock_t *s, const void *data, uint32_t length)
{
    if (s->state != PORT_SOCK_CONNECTED || s->pcb == NULL) {
        return PORT_SOCK_ERR;
    }
    uint32_t room = tcp_sndbuf(s->pcb);
    if (length > room) {
        length = room;
    }
    if (length == 0) {
        return 0;
    }
    if (tcp_write(s->pcb, data, (u16_t)(length > 0xFFFFU ? 0xFFFFU : length), TCP_WRITE_FLAG_COPY) != ERR_OK) {
        return 0; /* no memory for it just now: try again */
    }
    (void)tcp_output(s->pcb);
    return (int32_t)length;
}

static int32_t sock_receive(netsock_t *s, void *out, uint32_t max)
{
    if (s->rx == NULL) {
        return s->state == PORT_SOCK_FAILED ? PORT_SOCK_ERR : 0;
    }
    uint32_t n = s->rx->tot_len;
    if (n > max) {
        n = max;
    }
    (void)pbuf_copy_partial(s->rx, out, (u16_t)n, 0);
    s->rx = pbuf_free_header(s->rx, (u16_t)n);
    if (s->pcb != NULL) {
        tcp_recved(s->pcb, (u16_t)n);
    }
    return (int32_t)n;
}

static int32_t run_request(netsock_memory_t *m)
{
    if (m->op == PORT_SOCK_OPEN) {
        return sock_open(m, m->buf, m->len, m->arg);
    }
    if (m->handle < 0 || (uint32_t)m->handle >= SOCKS || !m->socks[m->handle].used) {
        return PORT_SOCK_ERR;
    }
    netsock_t *s = &m->socks[m->handle];
    switch (m->op) {
    case PORT_SOCK_STATE:
        return s->state;
    case PORT_SOCK_SEND:
        return sock_send(s, m->buf, m->len);
    case PORT_SOCK_RECV:
        return sock_receive(s, m->buf, m->len);
    case PORT_SOCK_CLOSE:
        sock_free(s);
        return 0;
    default:
        return PORT_SOCK_ERR;
    }
}

/* ---- Clock: SNTP over UDP (network task only) ---- */

static void ntp_send(netsock_memory_t *m)
{
    struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, 48, PBUF_RAM);

    if (p == NULL) {
        return;
    }
    memset(p->payload, 0, 48);
    ((uint8_t *)p->payload)[0] = 0x1B; /* version 3, client */
    (void)udp_sendto(m->ntp, p, &m->ntp_server, NTP_PORT);
    pbuf_free(p);
    m->ntp_step = 2;
}

static void ntp_receive(void *arg, struct udp_pcb *pcb, struct pbuf *p, const ip_addr_t *from, u16_t port)
{
    netsock_memory_t *m = arg;
    uint8_t t[4];

    (void)pcb;
    (void)from;
    (void)port;
    if (p->tot_len >= 48U && pbuf_copy_partial(p, t, 4, 40) == 4) {
        const uint32_t seconds = ((uint32_t)t[0] << 24) | ((uint32_t)t[1] << 16) | ((uint32_t)t[2] << 8) | t[3];
        if (seconds > NTP_UNIX_OFFSET) {
            m->ntp_unix = seconds - (uint32_t)NTP_UNIX_OFFSET;
            m->ntp_at_ms = os_time_ms();
            m->ntp_next_ms = m->ntp_at_ms + NTP_REFRESH_MS;
            m->ntp_step = 0;
            board_log("Network clock set: %lu s since 1970", (unsigned long)m->ntp_unix);
        }
    }
    pbuf_free(p);
}

static void ntp_resolved(const char *name, const ip_addr_t *address, void *arg)
{
    netsock_memory_t *m = arg;

    (void)name;
    if (address != NULL && m->ntp_step == 1) {
        m->ntp_server = *address;
        ntp_send(m);
    }
}

static void ntp_start(netsock_memory_t *m)
{
    m->ntp_step = 1;
    m->ntp_next_ms = os_time_ms() + NTP_TIMEOUT_MS; /* the deadline of this try */
    const err_t r = dns_gethostbyname("pool.ntp.org", &m->ntp_server, ntp_resolved, m);
    if (r == ERR_OK) {
        ntp_send(m);
    }
}

/* ---- Called by the driver ---- */

void netsock_set(netsock_memory_t *m)
{
    mem = m;
}

void netsock_address_ready(netsock_memory_t *m)
{
    ip_addr_t d;

    /* The server DHCP gave stays first; Google's follow as the fall-back. */
    if (ip_addr_isany(dns_getserver(0))) {
        IP_ADDR4(&d, 8, 8, 8, 8);
        dns_setserver(0, &d);
        IP_ADDR4(&d, 8, 8, 4, 4);
        dns_setserver(1, &d);
    } else {
        IP_ADDR4(&d, 8, 8, 8, 8);
        dns_setserver(1, &d);
    }
    if (m->ntp == NULL) {
        m->ntp = udp_new();
        if (m->ntp != NULL) {
            (void)udp_bind(m->ntp, IP_ADDR_ANY, 0);
            udp_recv(m->ntp, ntp_receive, m);
        }
    }
    m->ntp_step = 0;
    m->ntp_next_ms = os_time_ms();
}

void netsock_poll(netsock_memory_t *m)
{
    if (m->pending != 0) {
        m->result = run_request(m);
        m->pending = 0;
    }
    if (m->ntp == NULL) {
        return;
    }
    const uint32_t now = os_time_ms();
    const bool due = (int32_t)(now - m->ntp_next_ms) >= 0;
    if (m->ntp_step == 0 && due) {
        ntp_start(m);
    } else if (m->ntp_step != 0 && due) {
        m->ntp_step = 0; /* no answer: ask again */
        m->ntp_next_ms = now;
    }
}

/* ---- Called by the kernel, from the Pod's task ---- */

int32_t port_sock(uint32_t op, int32_t handle, void *buf, uint32_t len, uint32_t arg)
{
    netsock_memory_t *m = mem;

    if (m == NULL || m->pending != 0) {
        return PORT_SOCK_ERR;
    }
    m->op = op;
    m->handle = handle;
    m->buf = buf;
    m->len = len;
    m->arg = arg;
    m->result = PORT_SOCK_ERR;
    __asm volatile("dmb" ::: "memory");
    m->pending = 1;
    for (uint32_t waited = 0; m->pending != 0; waited++) {
        if (waited >= REQUEST_WAIT_MS) {
            return PORT_SOCK_ERR;
        }
        os_sleep_ms(1);
    }
    return m->result;
}

uint32_t port_net_time(void)
{
    const netsock_memory_t *m = mem;

    if (m == NULL || m->ntp_unix == 0) {
        return 0;
    }
    return m->ntp_unix + (os_time_ms() - m->ntp_at_ms) / 1000U;
}
