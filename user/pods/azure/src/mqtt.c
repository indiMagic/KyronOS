#include "mqtt.h"

#include <stdio.h>
#include <string.h>

#include "embrin/kgate.h"
#include "tls.h"

#define KEEPALIVE_S 120U
#define PING_EVERY_MS 50000U
#define RX_MAX 1024U

static char device_id[48];
static bool connected;
static uint8_t rx[RX_MAX];
static size_t rx_len;
static uint32_t last_sent;
static char message[MQTT_MESSAGE_MAX];
static uint32_t message_count;

static size_t put_remaining(uint8_t *p, size_t n)
{
    size_t i = 0;

    do {
        uint8_t b = n % 128U;
        n /= 128U;
        p[i++] = n > 0 ? (uint8_t)(b | 0x80U) : b;
    } while (n > 0);
    return i;
}

static size_t put_text(uint8_t *p, const char *s)
{
    const size_t n = strlen(s);

    p[0] = (uint8_t)(n >> 8);
    p[1] = (uint8_t)n;
    memcpy(p + 2, s, n);
    return n + 2;
}

/* Sends one packet: first byte, then the body (the remaining length is added). */
static bool send_packet(uint8_t first, const uint8_t *body, size_t n)
{
    uint8_t head[5];
    head[0] = first;
    const size_t h = 1 + put_remaining(head + 1, n);

    if (tls_write(head, h) != 0 || (n > 0 && tls_write(body, n) != 0)) {
        return false;
    }
    last_sent = kg_time_ms();
    return true;
}

bool mqtt_begin(const char *hub, const char *device)
{
    uint8_t body[300];
    size_t n = 0;
    char user[160];

    snprintf(device_id, sizeof device_id, "%s", device);
    snprintf(user, sizeof user, "%s/%s/?api-version=2021-04-12", hub, device);
    connected = false;
    rx_len = 0;
    message[0] = '\0';
    n += put_text(body + n, "MQTT");
    body[n++] = 4;    /* protocol level 3.1.1 */
    body[n++] = 0x82; /* user name, clean session; the certificate is the password */
    body[n++] = (uint8_t)(KEEPALIVE_S >> 8);
    body[n++] = (uint8_t)KEEPALIVE_S;
    n += put_text(body + n, device);
    n += put_text(body + n, user);
    return send_packet(0x10, body, n);
}

static bool subscribe(void)
{
    uint8_t body[120];
    char topic[96];
    size_t n = 0;

    snprintf(topic, sizeof topic, "devices/%s/messages/devicebound/#", device_id);
    body[n++] = 0;
    body[n++] = 1; /* packet number */
    n += put_text(body + n, topic);
    body[n++] = 0; /* QoS 0 */
    if (!send_packet(0x82, body, n)) {
        return false;
    }
    /* Answers to the twin updates (not used, but the hub then knows we listen). */
    n = 0;
    body[n++] = 0;
    body[n++] = 2;
    n += put_text(body + n, "$iothub/twin/res/#");
    body[n++] = 0;
    return send_packet(0x82, body, n);
}

bool mqtt_report(const char *json)
{
    static unsigned request;
    uint8_t body[300];
    char topic[64];
    size_t n = 0;
    const size_t len = strlen(json);

    if (!connected || len > 200U) {
        return false;
    }
    snprintf(topic, sizeof topic, "$iothub/twin/PATCH/properties/reported/?$rid=%u", ++request);
    n += put_text(body + n, topic);
    memcpy(body + n, json, len);
    return send_packet(0x30, body, n + len);
}

bool mqtt_send(const char *json)
{
    uint8_t body[300];
    char topic[96];
    size_t n = 0;
    const size_t len = strlen(json);

    if (!connected || len > 200U) {
        return false;
    }
    snprintf(topic, sizeof topic, "devices/%s/messages/events/", device_id);
    n += put_text(body + n, topic);
    memcpy(body + n, json, len);
    return send_packet(0x30, body, n + len);
}

/* One complete packet is in rx[0..total); returns false if it is a failure. */
static bool handle(uint8_t first, const uint8_t *body, size_t n)
{
    char line[80];

    switch (first >> 4) {
    case 2: /* CONNACK */
        if (n < 2 || body[1] != 0) {
            snprintf(line, sizeof line, "MQTT refused, code %d", n >= 2 ? body[1] : -1);
            (void)kg_log(line, (uint32_t)strlen(line));
            return false;
        }
        connected = true;
        (void)kg_log("MQTT connected", 14);
        return subscribe();
    case 3: { /* PUBLISH from the cloud */
        if (n < 2) {
            return true;
        }
        const size_t topic = ((size_t)body[0] << 8) | body[1];
        size_t at = 2 + topic + (((first >> 1) & 3U) != 0 ? 2U : 0U);
        if (at > n) {
            return true;
        }
        if (topic >= 8 && memcmp(body + 2, "$iothub/", 8) == 0) {
            return true; /* an answer to a twin update, not a message for the user */
        }
        size_t len = n - at;
        if (len >= sizeof message) {
            len = sizeof message - 1U;
        }
        memcpy(message, body + at, len);
        message[len] = '\0';
        message_count++;
        snprintf(line, sizeof line, "From the cloud: %.60s", message);
        (void)kg_log(line, (uint32_t)strlen(line));
        return true;
    }
    default: /* SUBACK, PINGRESP */
        return true;
    }
}

bool mqtt_poll(void)
{
    const int r = tls_read(rx + rx_len, sizeof rx - rx_len);

    if (r < 0) {
        return false;
    }
    rx_len += (size_t)r;
    for (;;) {
        if (rx_len < 2) {
            return true;
        }
        size_t i = 1, length = 0, scale = 1;
        for (; i < rx_len && i < 5; i++) {
            length += (size_t)(rx[i] & 0x7FU) * scale;
            scale *= 128U;
            if ((rx[i] & 0x80U) == 0) {
                break;
            }
        }
        if (i >= rx_len || (rx[i] & 0x80U) != 0) {
            return rx_len < 5; /* the length is not complete yet */
        }
        const size_t total = i + 1 + length;
        if (total > sizeof rx) {
            return false; /* a packet we cannot hold */
        }
        if (rx_len < total) {
            return true;
        }
        if (!handle(rx[0], rx + i + 1, length)) {
            return false;
        }
        memmove(rx, rx + total, rx_len - total);
        rx_len -= total;
    }
}

bool mqtt_connected(void)
{
    return connected;
}

const char *mqtt_last_message(uint32_t *count)
{
    *count = message_count;
    return message;
}

bool mqtt_tick(void)
{
    if (connected && kg_time_ms() - last_sent > PING_EVERY_MS) {
        return send_packet(0xC0, NULL, 0);
    }
    return true;
}
