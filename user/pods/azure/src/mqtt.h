/* A small MQTT 3.1.1 client for Azure IoT Hub, over the TLS connection in tls.c. */
#ifndef MQTT_H
#define MQTT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MQTT_MESSAGE_MAX 160

/* Call once when TLS is up: sends CONNECT, then SUBSCRIBE for messages from the cloud. */
bool mqtt_begin(const char *hub, const char *device);
/* Reads what has arrived; returns false when the connection is gone. */
bool mqtt_poll(void);
/* True once the hub has accepted the connection. */
bool mqtt_connected(void);
/* Sends a telemetry message (QoS 0). */
bool mqtt_send(const char *json);
/* Writes the reported properties of the device twin, which the Azure portal shows. */
bool mqtt_report(const char *json);
/* The last message from the cloud, or an empty string, and how many have come. */
const char *mqtt_last_message(uint32_t *count);
/* Keep-alive: call about once a second. */
bool mqtt_tick(void);

#endif
