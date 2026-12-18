#include "tls.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "embrin/kgate.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/error.h"
#include "mbedtls/platform_time.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"

extern const char azure_root_ca[], azure_device_cert[], azure_device_key[];
extern const unsigned azure_root_ca_size, azure_device_cert_size, azure_device_key_size;

#define NET_SEND_FAILED (-0x004E)
#define NET_RECV_FAILED (-0x004C)
#define NET_CONN_RESET (-0x0050)
#define STEP_TIMEOUT_MS 30000U
#define WRITE_WAIT_MS 5000U

static int sock = -1;
static int state = TLS_IDLE;
static uint32_t started;
static char error[96];
static char hostname[80];
static bool configured;

static mbedtls_ssl_context ssl;
static mbedtls_ssl_config conf;
static mbedtls_entropy_context entropy;
static mbedtls_ctr_drbg_context drbg;
static mbedtls_x509_crt ca, own;
static mbedtls_pk_context key;

/* mbedTLS asks for these (see azure_mbedtls_config.h). */
long long pod_time(long long *t)
{
    const long long now = (long long)(uint32_t)kg_sock(KG_SOCK_TIME, 0, 0, 0, 0);

    if (t != NULL) {
        *t = now;
    }
    return now;
}

mbedtls_ms_time_t mbedtls_ms_time(void)
{
    return (mbedtls_ms_time_t)kg_time_ms();
}

static int hardware_random(void *unused, unsigned char *out, size_t len, size_t *olen)
{
    (void)unused;
    *olen = 0;
    for (size_t done = 0; done < len;) {
        const size_t n = len - done > 128U ? 128U : len - done;
        if (kg_random(out + done, (uint32_t)n) != 0) {
            return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
        }
        done += n;
    }
    *olen = len;
    return 0;
}

static int net_send(void *ctx, const unsigned char *buf, size_t len)
{
    (void)ctx;
    const int32_t n = kg_sock(KG_SOCK_SEND, sock, (void *)buf, (uint32_t)(len > 1024U ? 1024U : len), 0);

    if (n < 0) {
        return NET_SEND_FAILED;
    }
    return n == 0 ? MBEDTLS_ERR_SSL_WANT_WRITE : (int)n;
}

static int net_recv(void *ctx, unsigned char *buf, size_t len)
{
    (void)ctx;
    const int32_t n = kg_sock(KG_SOCK_RECV, sock, buf, (uint32_t)(len > 1024U ? 1024U : len), 0);

    if (n < 0) {
        return NET_RECV_FAILED;
    }
    if (n == 0) {
        return kg_sock(KG_SOCK_STATE, sock, 0, 0, 0) == KG_SOCK_CLOSED ? NET_CONN_RESET : MBEDTLS_ERR_SSL_WANT_READ;
    }
    return (int)n;
}

static void fail(const char *what, int code)
{
    char text[64] = "";

    if (code != 0) {
        mbedtls_strerror(code, text, sizeof text);
    }
    snprintf(error, sizeof error, "%s%s%s (-0x%04X)", what, code != 0 ? ": " : "", text, (unsigned)(code < 0 ? -code : code));
    state = TLS_FAILED;
    (void)kg_log(error, (uint32_t)strlen(error));
}

static void release(void)
{
    if (configured) {
        mbedtls_ssl_free(&ssl);
        mbedtls_ssl_config_free(&conf);
        mbedtls_ctr_drbg_free(&drbg);
        mbedtls_entropy_free(&entropy);
        mbedtls_x509_crt_free(&ca);
        mbedtls_x509_crt_free(&own);
        mbedtls_pk_free(&key);
        configured = false;
    }
    if (sock >= 0) {
        (void)kg_sock(KG_SOCK_CLOSE, sock, 0, 0, 0);
        sock = -1;
    }
}

static bool configure(void)
{
    static const uint16_t groups[] = {MBEDTLS_SSL_IANA_TLS_GROUP_SECP256R1, MBEDTLS_SSL_IANA_TLS_GROUP_NONE};
    static const int suites[] = {MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256, 0};
    int r;

    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_init(&conf);
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&drbg);
    mbedtls_x509_crt_init(&ca);
    mbedtls_x509_crt_init(&own);
    mbedtls_pk_init(&key);
    configured = true;

    if ((r = mbedtls_entropy_add_source(&entropy, hardware_random, NULL, 32, MBEDTLS_ENTROPY_SOURCE_STRONG)) != 0 ||
        (r = mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, (const unsigned char *)"embrinos", 8)) != 0) {
        fail("random numbers", r);
        return false;
    }
    if ((r = mbedtls_x509_crt_parse(&ca, (const unsigned char *)azure_root_ca, azure_root_ca_size)) != 0) {
        fail("root certificate", r);
        return false;
    }
    if ((r = mbedtls_x509_crt_parse(&own, (const unsigned char *)azure_device_cert, azure_device_cert_size)) != 0) {
        fail("device certificate", r);
        return false;
    }
    if ((r = mbedtls_pk_parse_key(&key, (const unsigned char *)azure_device_key, azure_device_key_size, NULL, 0,
                                  mbedtls_ctr_drbg_random, &drbg)) != 0) {
        fail("device key", r);
        return false;
    }
    if ((r = mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                         MBEDTLS_SSL_PRESET_DEFAULT)) != 0) {
        fail("TLS settings", r);
        return false;
    }
    mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&conf, &ca, NULL);
    mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, &drbg);
    mbedtls_ssl_conf_groups(&conf, groups);
    mbedtls_ssl_conf_ciphersuites(&conf, suites);
    if ((r = mbedtls_ssl_conf_own_cert(&conf, &own, &key)) != 0 || (r = mbedtls_ssl_setup(&ssl, &conf)) != 0 ||
        (r = mbedtls_ssl_set_hostname(&ssl, hostname)) != 0) {
        fail("TLS setup", r);
        return false;
    }
    mbedtls_ssl_set_bio(&ssl, NULL, net_send, net_recv, NULL);
    return true;
}

void tls_start(const char *host, uint16_t port)
{
    release();
    error[0] = '\0';
    snprintf(hostname, sizeof hostname, "%s", host);
    sock = (int)kg_sock(KG_SOCK_OPEN, 0, hostname, (uint32_t)strlen(hostname), port);
    started = kg_time_ms();
    state = sock < 0 ? TLS_FAILED : TLS_CONNECTING;
    if (sock < 0) {
        snprintf(error, sizeof error, "no socket free");
    }
}

int tls_step(void)
{
    if (state == TLS_CONNECTING) {
        const int32_t s = kg_sock(KG_SOCK_STATE, sock, 0, 0, 0);
        if (s == KG_SOCK_CONNECTED) {
            if (configure()) {
                state = TLS_HANDSHAKE;
                started = kg_time_ms();
            }
        } else if (s != KG_SOCK_CONNECTING) {
            fail("TCP connection failed", 0);
        } else if (kg_time_ms() - started > STEP_TIMEOUT_MS) {
            fail("TCP connection timed out", 0);
        }
    } else if (state == TLS_HANDSHAKE) {
        const int r = mbedtls_ssl_handshake(&ssl);
        if (r == 0) {
            state = TLS_READY;
            char line[80];
            snprintf(line, sizeof line, "TLS up: %s", mbedtls_ssl_get_ciphersuite(&ssl));
            (void)kg_log(line, (uint32_t)strlen(line));
        } else if (r != MBEDTLS_ERR_SSL_WANT_READ && r != MBEDTLS_ERR_SSL_WANT_WRITE) {
            fail("TLS handshake", r);
            const uint32_t flags = mbedtls_ssl_get_verify_result(&ssl);
            if (flags != 0 && flags != 0xFFFFFFFFU) {
                char line[80];
                snprintf(line, sizeof line, "certificate check flags 0x%X", (unsigned)flags);
                (void)kg_log(line, (uint32_t)strlen(line));
            }
        } else if (kg_time_ms() - started > STEP_TIMEOUT_MS) {
            fail("TLS handshake timed out", 0);
        }
    }
    return state;
}

int tls_read(void *buf, size_t len)
{
    if (state != TLS_READY) {
        return -1;
    }
    const int r = mbedtls_ssl_read(&ssl, buf, len);
    if (r > 0) {
        return r;
    }
    if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) {
        return 0;
    }
    fail("TLS read", r);
    return -1;
}

int tls_write(const void *buf, size_t len)
{
    const uint8_t *p = buf;
    const uint32_t begin = kg_time_ms();

    while (len > 0 && state == TLS_READY) {
        const int r = mbedtls_ssl_write(&ssl, p, len);
        if (r > 0) {
            p += r;
            len -= (size_t)r;
        } else if (r == MBEDTLS_ERR_SSL_WANT_WRITE || r == MBEDTLS_ERR_SSL_WANT_READ) {
            if (kg_time_ms() - begin > WRITE_WAIT_MS) {
                fail("TLS write timed out", 0);
                return -1;
            }
            kg_sleep_ms(2);
        } else {
            fail("TLS write", r);
            return -1;
        }
    }
    return len == 0 ? 0 : -1;
}

void tls_close(void)
{
    if (state == TLS_READY) {
        (void)mbedtls_ssl_close_notify(&ssl);
    }
    release();
    state = TLS_IDLE;
}

const char *tls_error(void)
{
    return error;
}
