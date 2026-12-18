/* A TLS 1.2 connection over the kernel's sockets, signed in with this board's certificate. Every
 * call returns at once; tls_step does the next piece of work. */
#ifndef TLS_H
#define TLS_H

#include <stddef.h>
#include <stdint.h>

#define TLS_IDLE 0
#define TLS_CONNECTING 1 /* TCP connection and name lookup */
#define TLS_HANDSHAKE 2
#define TLS_READY 3
#define TLS_FAILED 4

/* Starts a connection; the clock must be set. */
void tls_start(const char *host, uint16_t port);
/* Does the next piece of work; returns one of the TLS_ states. */
int tls_step(void);
/* Reads up to "len" bytes: the number read, 0 if none yet, or -1 if the connection is gone. */
int tls_read(void *buf, size_t len);
/* Writes all of "len" bytes; 0, or -1 if the connection is gone. */
int tls_write(const void *buf, size_t len);
void tls_close(void);
/* Text for the last failure. */
const char *tls_error(void);

#endif
