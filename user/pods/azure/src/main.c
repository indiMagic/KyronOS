/* Azure IoT: sends the board's readings to an Azure IoT Hub over MQTT with TLS, signing in with
 * the board's own certificate, and shows what the cloud sends back. */
#include <stdio.h>
#include <string.h>

#include "embrin/kgate.h"
#include "mqtt.h"
#include "pg.h"
#include "tls.h"

#define HUB "embrinos-iot-hub.azure-devices.net"
#define HUB_PORT 8883
#define DEVICE "stm32h747-disco"
#define SEND_EVERY_MS 10000U
#define RETRY_MS 10000U

enum { R_NETWORK, R_CLOCK, R_TLS, R_MQTT, R_SENT, R_CLOUD, R_COUNT };
static const char *const names[R_COUNT] = {"Network", "Clock", "TLS", "MQTT", "Sent", "Cloud"};
static char value[R_COUNT][72];

static bool network_ready;
static bool clock_set;
static bool tls_started, mqtt_started;
static uint32_t retry_at, last_send, sent_count;
static char last_json[100];

static void network(void)
{
    kg_net_t n;
    const int32_t r = kg_net_status(&n);

    network_ready = false;
    if (r == KG_ERR_OFF) {
        strcpy(value[R_NETWORK], "off: set ethernet = on in embrin.cfg");
    } else if (r < 0) {
        strcpy(value[R_NETWORK], "did not start");
    } else if (n.state == KG_NET_READY) {
        network_ready = true;
        snprintf(value[R_NETWORK], sizeof value[0], "%u.%u.%u.%u", (unsigned)(n.ip & 255U),
                 (unsigned)((n.ip >> 8) & 255U), (unsigned)((n.ip >> 16) & 255U), (unsigned)(n.ip >> 24));
    } else {
        strcpy(value[R_NETWORK], n.state == KG_NET_LINK ? "waiting for an address" : "no cable");
    }
}

static void clock_check(void)
{
    const uint32_t t = (uint32_t)kg_sock(KG_SOCK_TIME, 0, 0, 0, 0);

    clock_set = t != 0;
    if (!clock_set) {
        strcpy(value[R_CLOCK], "not set yet");
    } else {
        const uint32_t day = t % 86400U;
        snprintf(value[R_CLOCK], sizeof value[0], "%02u:%02u:%02u UTC", (unsigned)(day / 3600U),
                 (unsigned)(day / 60U % 60U), (unsigned)(day % 60U));
    }
}

static void telemetry(void)
{
    kg_chip_t chip = {0, 0, 0};
    const int32_t t = (int32_t)kg_time_ms() / 1000;

    (void)kg_sensor(KG_SENSOR_CHIP, &chip);
    snprintf(last_json, sizeof last_json, "{\"temperature_c\":%ld.%02ld,\"supply_mv\":%lu,\"uptime_s\":%ld}",
             (long)(chip.temperature_mc / 1000), (long)((chip.temperature_mc < 0 ? -chip.temperature_mc : chip.temperature_mc) % 1000 / 10),
             (unsigned long)chip.supply_mv, (long)t);
    if (mqtt_send(last_json)) {
        sent_count++;
    }
    last_send = kg_time_ms();
}

static void connection(void)
{
    const uint32_t now = kg_time_ms();

    if (!network_ready || !clock_set) {
        strcpy(value[R_TLS], "waiting for network and clock");
        return;
    }
    if (!tls_started) {
        if ((int32_t)(now - retry_at) < 0) {
            return;
        }
        tls_start(HUB, HUB_PORT);
        tls_started = true;
        mqtt_started = false;
    }
    const int s = tls_step();
    switch (s) {
    case TLS_CONNECTING:
        strcpy(value[R_TLS], "connecting to the hub");
        break;
    case TLS_HANDSHAKE:
        strcpy(value[R_TLS], "handshake");
        break;
    case TLS_READY:
        strcpy(value[R_TLS], "secure, certificate checked");
        if (!mqtt_started) {
            mqtt_started = true;
            strcpy(value[R_MQTT], "signing in");
            if (!mqtt_begin(HUB, DEVICE)) {
                tls_started = false;
            }
        } else if (!mqtt_poll() || !mqtt_tick()) {
            snprintf(value[R_MQTT], sizeof value[0], "connection lost, retrying");
            tls_close();
            tls_started = false;
            retry_at = now + RETRY_MS;
        } else if (mqtt_connected()) {
            strcpy(value[R_MQTT], "signed in as " DEVICE);
            if (now - last_send >= SEND_EVERY_MS) {
                telemetry();
            }
        }
        break;
    case TLS_FAILED:
        snprintf(value[R_TLS], sizeof value[0], "%.70s", tls_error());
        strcpy(value[R_MQTT], "-");
        tls_close();
        tls_started = false;
        retry_at = now + RETRY_MS;
        break;
    default:
        break;
    }
}

int pod_main(void)
{
    char last[R_COUNT][72] = {{0}};

    strcpy(value[R_MQTT], "-");
    for (;;) {
        network();
        clock_check();
        connection();
        if (sent_count > 0) {
            snprintf(value[R_SENT], sizeof value[0], "%lu: %s", (unsigned long)sent_count, last_json);
        } else {
            strcpy(value[R_SENT], "nothing yet");
        }
        uint32_t count;
        const char *m = mqtt_last_message(&count);
        snprintf(value[R_CLOUD], sizeof value[0], "%s", count > 0 ? m : "nothing yet");

        pg_background(PG_BLACK, PG_BLACK);
        pg_text(28, 10, 26, PG_WHITE, "Azure IoT Hub");
        pg_text(28, 42, 16, PG_GREY, HUB);
        for (int i = 0; i < R_COUNT; i++) {
            const int y = 66 + i * 58;
            pg_round(12, y, PG_W - 24, 52, 10, PG_CARD, PG_CARD, 255);
            pg_text(28, y + 14, 20, PG_GREY, names[i]);
            pg_text(170, y + 14, 18, PG_WHITE, value[i]);
            if (i != R_CLOCK && strcmp(last[i], value[i]) != 0) { /* log changes for the serial log */
                char line[110];
                const int n = snprintf(line, sizeof line, "Azure: %s: %s", names[i], value[i]);
                (void)kg_log(line, (uint32_t)(n > 100 ? 100 : n));
                strcpy(last[i], value[i]);
            }
        }
        pg_show();
        (void)pg_frame(100);
    }
}
