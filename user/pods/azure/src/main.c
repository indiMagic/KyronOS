/* Azure IoT: a wall-thermostat style screen for the chip's temperature that also sends the readings
 * to an Azure IoT Hub over MQTT with TLS, signing in with the board's own certificate. The minus
 * and plus buttons set an alert limit; the menu icon opens the settings (how often to send, C or
 * F); tapping the number switches C and F. Messages sent from the cloud replace the status line. */
#include <stdio.h>
#include <string.h>

#include "embrin/kgate.h"
#include "mqtt.h"
#include "pg.h"
#include "tls.h"

#define HUB "embrinos-iot-hub.azure-devices.net"
#define HUB_PORT 8883
#define DEVICE "stm32h747-disco"
#define RETRY_MS 10000U

/* ---- Connection: network, clock, TLS, MQTT ---- */

enum { CLOUD_WAITING, CLOUD_CONNECTING, CLOUD_ONLINE, CLOUD_RETRY };
static int cloud = CLOUD_WAITING;
static char cloud_note[72] = "waiting for the network";
static kg_net_t net;
static bool network_ready, clock_set;
static bool tls_started, mqtt_started;
static uint32_t retry_at, last_send, sent_count;
static const uint32_t intervals_ms[4] = {5000U, 10000U, 30000U, 60000U};
static int interval_index = 3;
static int alert_c = 45; /* the alert limit, degrees C */

static void log_change(const char *what, const char *text)
{
    static char last[3][72];
    static const char *seen[3];
    int slot = 0;

    for (; slot < 3; slot++) {
        if (seen[slot] == what || seen[slot] == NULL) {
            break;
        }
    }
    if (slot == 3 || strcmp(last[slot], text) == 0) {
        return;
    }
    seen[slot] = what;
    snprintf(last[slot], sizeof last[slot], "%s", text);
    char line[110];
    const int n = snprintf(line, sizeof line, "Azure: %s: %s", what, text);
    (void)kg_log(line, (uint32_t)(n > 100 ? 100 : n));
}

static void note(int state, const char *text)
{
    cloud = state;
    snprintf(cloud_note, sizeof cloud_note, "%s", text);
    log_change("Cloud", text);
}

static void network(void)
{
    const int32_t r = kg_net_status(&net);

    network_ready = r == 0 && net.state == KG_NET_READY;
    if (r != 0) {
        net.state = KG_NET_NO_LINK;
    }
    if (!network_ready) {
        note(CLOUD_WAITING, r == KG_ERR_OFF ? "Ethernet is off in embrin.cfg"
                            : net.state == KG_NET_LINK ? "waiting for an address" : "no cable");
    }
}

static uint32_t last_report;

static void telemetry(const kg_chip_t *chip)
{
    char json[140];
    const long t = chip->temperature_mc;
    const long a = t < 0 ? -t : t;

    snprintf(json, sizeof json, "{\"temperature_c\":%ld.%02ld,\"supply_mv\":%lu,\"uptime_s\":%lu,\"alert_limit_c\":%d,\"alert\":%d}",
             t / 1000, a % 1000 / 10, (unsigned long)chip->supply_mv, (unsigned long)(kg_time_ms() / 1000U), alert_c,
             t >= alert_c * 1000L ? 1 : 0);
    if (mqtt_send(json)) {
        sent_count++;
    }
    last_send = kg_time_ms();
    if (last_report == 0 || last_send - last_report >= 30000U) { /* the twin: readable in the portal */
        if (mqtt_report(json)) {
            last_report = last_send;
        }
    }
}

static void connection(const kg_chip_t *chip)
{
    const uint32_t now = kg_time_ms();

    clock_set = kg_sock(KG_SOCK_TIME, 0, 0, 0, 0) != 0;
    if (!network_ready) {
        return;
    }
    if (!clock_set) {
        note(CLOUD_WAITING, "setting the clock");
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
    switch (tls_step()) {
    case TLS_CONNECTING:
        note(CLOUD_CONNECTING, "connecting to the hub");
        break;
    case TLS_HANDSHAKE:
        note(CLOUD_CONNECTING, "securing the connection");
        break;
    case TLS_READY:
        if (!mqtt_started) {
            mqtt_started = true;
            note(CLOUD_CONNECTING, "signing in");
            if (!mqtt_begin(HUB, DEVICE)) {
                tls_started = false;
            }
        } else if (!mqtt_poll() || !mqtt_tick()) {
            note(CLOUD_RETRY, "connection lost, retrying");
            tls_close();
            tls_started = false;
            retry_at = now + RETRY_MS;
        } else if (mqtt_connected()) {
            note(CLOUD_ONLINE, "signed in with the device certificate");
            if (now - last_send >= intervals_ms[interval_index]) {
                telemetry(chip);
            }
        }
        break;
    case TLS_FAILED:
        note(CLOUD_RETRY, tls_error());
        tls_close();
        tls_started = false;
        retry_at = now + RETRY_MS;
        break;
    default:
        break;
    }
}

/* ---- Drawing ---- */

#define PAGE PG_WHITE
#define INK PG_RGB(24, 24, 26)
#define MUTED PG_RGB(118, 118, 124)
#define CARD PG_RGB(244, 244, 246)
#define ORANGE PG_RGB(255, 120, 0)
#define FACE PG_RGB(22, 22, 24)
#define BEZEL PG_RGB(46, 46, 49)
#define DIM PG_RGB(150, 150, 156)
#define ALERT_MIN 30
#define ALERT_MAX 70
#define PI_F 3.14159265f

#define TX 24 /* the thermostat body, on the left */
#define TY 16
#define TS 400
#define MX 224 /* its centre line */
#define ICON_Y 72
#define MENU_X 362
#define MINUS_X 116
#define PLUS_X 332
#define PILL_Y 304
#define PILL_CY 328

static float to_unit(float celsius, bool fahrenheit)
{
    return fahrenheit ? celsius * 9.0f / 5.0f + 32.0f : celsius;
}

static float fsin(float x)
{
    while (x > PI_F) {
        x -= 2.0f * PI_F;
    }
    while (x < -PI_F) {
        x += 2.0f * PI_F;
    }
    if (x > PI_F / 2.0f) {
        x = PI_F - x;
    } else if (x < -PI_F / 2.0f) {
        x = -PI_F - x;
    }
    const float x2 = x * x;

    return x * (1.0f - x2 / 6.0f * (1.0f - x2 / 20.0f * (1.0f - x2 / 42.0f * (1.0f - x2 / 72.0f))));
}

static float fcos(float x)
{
    return fsin(x + PI_F / 2.0f);
}

/* ---- Thin-stroke digits, so the big number looks light ---- */

static float dg_x, dg_y, dg_h, dg_w;
static uint16_t dg_color;

static void seg(float x0, float y0, float x1, float y1)
{
    pg_line(dg_x + x0 * dg_h, dg_y + y0 * dg_h, dg_x + x1 * dg_h, dg_y + y1 * dg_h, dg_w, dg_color);
}

static void arc(float cx, float cy, float rx, float ry, float a0, float a1)
{
    const int steps = (int)((a1 - a0) / 0.35f) + 2;
    float px = cx + rx * fcos(a0), py = cy + ry * fsin(a0);

    for (int i = 1; i <= steps; i++) {
        const float a = a0 + (a1 - a0) * (float)i / (float)steps;
        const float x = cx + rx * fcos(a), y = cy + ry * fsin(a);
        seg(px, py, x, y);
        px = x, py = y;
    }
}

/* One digit, 0.6 of its height wide. */
static void digit(float x, float y, float h, float stroke, char c, uint16_t color)
{
    dg_x = x, dg_y = y, dg_h = h, dg_w = stroke, dg_color = color;
    switch (c) {
    case '0': arc(0.3f, 0.5f, 0.3f, 0.5f, 0, 2 * PI_F); break;
    case '1': seg(0.12f, 0.2f, 0.38f, 0); seg(0.38f, 0, 0.38f, 1); break;
    case '2': arc(0.3f, 0.29f, 0.27f, 0.27f, PI_F, 2.25f * PI_F); seg(0.49f, 0.48f, 0.03f, 1); seg(0.03f, 1, 0.6f, 1); break;
    case '3': arc(0.3f, 0.26f, 0.26f, 0.26f, 1.15f * PI_F, 2.5f * PI_F); arc(0.3f, 0.75f, 0.25f, 0.25f, 1.5f * PI_F, 2.85f * PI_F); break;
    case '4': seg(0.46f, 1, 0.46f, 0); seg(0.46f, 0, 0, 0.68f); seg(0, 0.68f, 0.6f, 0.68f); break;
    case '5': seg(0.56f, 0, 0.1f, 0); seg(0.1f, 0, 0.06f, 0.45f); arc(0.3f, 0.72f, 0.28f, 0.28f, 1.3f * PI_F, 2.8f * PI_F); break;
    case '6': arc(0.3f, 0.7f, 0.28f, 0.3f, 0, 2 * PI_F); seg(0.52f, 0, 0.2f, 0.28f); seg(0.2f, 0.28f, 0.02f, 0.7f); break;
    case '7': seg(0, 0, 0.6f, 0); seg(0.6f, 0, 0.2f, 1); break;
    case '8': arc(0.3f, 0.25f, 0.23f, 0.25f, 0, 2 * PI_F); arc(0.3f, 0.74f, 0.27f, 0.26f, 0, 2 * PI_F); break;
    case '9': arc(0.3f, 0.3f, 0.28f, 0.3f, 0, 2 * PI_F); seg(0.08f, 1, 0.4f, 0.72f); seg(0.4f, 0.72f, 0.58f, 0.3f); break;
    case '-': seg(0.1f, 0.5f, 0.5f, 0.5f); break;
    default: break;
    }
}

/* Draws "text" (digits and a minus) centred on "cx"; returns the right edge. */
static float big_number(float cx, float y, float h, const char *text, uint16_t color)
{
    const float step = h * 0.78f;
    const float total = step * (float)(strlen(text) - 1) + h * 0.6f;
    float x = cx - total / 2.0f;

    for (const char *p = text; *p != '\0'; p++, x += step) {
        digit(x, y, h, h * 0.055f + 2.0f, *p, color);
    }
    return cx + total / 2.0f;
}

/* ---- Small pieces ---- */

static void cloud_icon(int cx, int cy, uint16_t color, uint16_t dot)
{
    pg_circle((float)cx - 9, (float)cy + 2, 8, color, 255);
    pg_circle((float)cx + 1, (float)cy - 5, 11, color, 255);
    pg_circle((float)cx + 12, (float)cy + 3, 8, color, 255);
    pg_round(cx - 17, cy + 2, 37, 9, 4, color, color, 255);
    pg_circle((float)cx + 17, (float)cy + 12, 6, FACE, 255);
    pg_circle((float)cx + 17, (float)cy + 12, 4, dot, 255);
}

static void snowflake(int cx, int cy, uint16_t color)
{
    for (int i = 0; i < 3; i++) {
        const float a = PI_F * (float)i / 3.0f;
        pg_line((float)cx + 13 * fcos(a), (float)cy + 13 * fsin(a), (float)cx - 13 * fcos(a), (float)cy - 13 * fsin(a), 2.5f, color);
    }
    pg_circle((float)cx, (float)cy, 3, color, 255);
}

static void warning_icon(int cx, int cy, uint16_t color)
{
    pg_line((float)cx, (float)cy - 14, (float)cx - 14, (float)cy + 11, 3.0f, color);
    pg_line((float)cx, (float)cy - 14, (float)cx + 14, (float)cy + 11, 3.0f, color);
    pg_line((float)cx - 14, (float)cy + 11, (float)cx + 14, (float)cy + 11, 3.0f, color);
    pg_line((float)cx, (float)cy - 4, (float)cx, (float)cy + 3, 3.0f, color);
    pg_circle((float)cx, (float)cy + 7, 1.8f, color, 255);
}

static void menu_icon(int cx, int cy, bool open, uint16_t color)
{
    if (open) {
        pg_line((float)cx - 10, (float)cy - 10, (float)cx + 10, (float)cy + 10, 3.0f, color);
        pg_line((float)cx + 10, (float)cy - 10, (float)cx - 10, (float)cy + 10, 3.0f, color);
        return;
    }
    for (int i = -1; i <= 1; i++) {
        pg_line((float)cx - 11, (float)(cy + i * 9), (float)cx + 11, (float)(cy + i * 9), 3.0f, color);
    }
}

static void round_button(int cx, int cy, bool plus)
{
    pg_circle((float)cx, (float)cy, 23, BEZEL, 255);
    pg_circle((float)cx, (float)cy, 21, FACE, 255);
    pg_line((float)cx - 8, (float)cy, (float)cx + 8, (float)cy, 3.0f, PG_WHITE);
    if (plus) {
        pg_line((float)cx, (float)cy - 8, (float)cx, (float)cy + 8, 3.0f, PG_WHITE);
    }
}

static void pill(int x, int y, int w, int h, const char *label, bool on, uint16_t text_color_off)
{
    pg_round(x, y, w, h, h / 2, on ? ORANGE : BEZEL, on ? ORANGE : BEZEL, 255);
    if (!on) {
        pg_round(x + 2, y + 2, w - 4, h - 4, h / 2 - 2, FACE, FACE, 255);
    }
    pg_text_centred(x + w / 2, y + h / 2 - 8, 15, on ? PG_WHITE : text_color_off, label);
}

static void side_stat(int x, int y, const char *label, const char *value, const char *unit, const char *sub)
{
    pg_round(x - 1, y + 2, 154, 90, 15, PG_RGB(60, 60, 70), PG_RGB(60, 60, 70), 14);
    pg_round(x - 3, y + 4, 158, 92, 17, PG_RGB(60, 60, 70), PG_RGB(60, 60, 70), 8);
    pg_round(x, y, 152, 88, 14, CARD, CARD, 255);
    pg_text(x + 14, y + 12, 11, MUTED, label);
    pg_text(x + 14, y + 30, 24, INK, value);
    if (unit != NULL) {
        pg_text(x + 14 + pg_text_width(24, value) + 5, y + 39, 12, MUTED, unit);
    }
    if (sub != NULL) {
        pg_text(x + 14, y + 66, 11, MUTED, sub);
    }
}

static bool menu_open;

static void draw(const kg_chip_t *chip, float celsius, bool fahrenheit, uint32_t last_message_at)
{
    char text[64], text2[32];
    const bool over = celsius >= (float)alert_c;
    const uint16_t dot = cloud == CLOUD_ONLINE ? PG_GREEN : cloud == CLOUD_RETRY ? PG_RED : ORANGE;

    pg_background(PAGE, PAGE);

    /* Left column: supply, uptime, Ethernet. */
    snprintf(text, sizeof text, "%lu.%02lu", (unsigned long)(chip->supply_mv / 1000U), (unsigned long)(chip->supply_mv % 1000U / 10U));
    side_stat(456, 40, "SUPPLY", text, "V", "analog supply");
    const uint32_t up = kg_time_ms() / 1000U;
    if (up >= 3600U) {
        snprintf(text, sizeof text, "%lu:%02lu", (unsigned long)(up / 3600U), (unsigned long)(up / 60U % 60U));
        side_stat(456, 144, "UPTIME", text, "h", "since start-up");
    } else {
        snprintf(text, sizeof text, "%lu:%02lu", (unsigned long)(up / 60U), (unsigned long)(up % 60U));
        side_stat(456, 144, "UPTIME", text, "min", "since start-up");
    }
    if (network_ready) {
        snprintf(text, sizeof text, "%lu", (unsigned long)net.speed_mbit);
        snprintf(text2, sizeof text2, "%u.%u.%u.%u", (unsigned)(net.ip & 255U), (unsigned)((net.ip >> 8) & 255U),
                 (unsigned)((net.ip >> 16) & 255U), (unsigned)(net.ip >> 24));
        side_stat(456, 248, "ETHERNET", text, "Mbit/s", text2);
    } else {
        side_stat(456, 248, "ETHERNET", "-", NULL, net.state == KG_NET_LINK ? "no address" : "no cable");
    }

    /* Right column: cloud, messages sent, clock. */
    side_stat(620, 40, "CLOUD", cloud == CLOUD_ONLINE ? "Online" : cloud == CLOUD_RETRY ? "Retry" : "Wait", NULL, "Azure IoT Hub");
    snprintf(text, sizeof text, "%lu", (unsigned long)sent_count);
    snprintf(text2, sizeof text2, "every %lu s", (unsigned long)(intervals_ms[interval_index] / 1000U));
    side_stat(620, 144, "SENT", text, "msgs", text2);
    const uint32_t t = (uint32_t)kg_sock(KG_SOCK_TIME, 0, 0, 0, 0);
    if (t != 0) {
        const uint32_t day = t % 86400U;
        snprintf(text, sizeof text, "%02u:%02u", (unsigned)(day / 3600U), (unsigned)(day / 60U % 60U));
        side_stat(620, 248, "CLOCK", text, "UTC", "from the internet");
    } else {
        side_stat(620, 248, "CLOCK", "-", NULL, "not set yet");
    }

    /* The thermostat body. */
    for (int i = 0; i < 9; i++) { /* a soft shadow: layers that grow and fade */
        const int g = 3 + i * 2;
        pg_round(TX - g + 4, TY + 16 - g + 6, TS + 2 * g - 8, TS + 2 * g - 8, 124 + g - 4, PG_RGB(60, 60, 70), PG_RGB(60, 60, 70), 9);
    }
    pg_round(TX, TY, TS, TS, 124, PG_RGB(8, 8, 9), PG_RGB(8, 8, 9), 255);
    pg_round(TX + 7, TY + 7, TS - 14, TS - 14, 118, FACE, FACE, 255);

    cloud_icon(MX - 138, ICON_Y, PG_WHITE, dot);
    if (over) {
        warning_icon(MX, ICON_Y, ORANGE);
    } else {
        snowflake(MX, ICON_Y, PG_WHITE);
    }
    menu_icon(MENU_X, ICON_Y, menu_open, PG_WHITE);

    uint32_t count;
    const char *message = mqtt_last_message(&count);
    const bool has_message = count > 0 && kg_time_ms() - last_message_at < 20000U;
    if (has_message) { /* a message from the cloud replaces the status line */
        const int w = pg_text_width(14, message) + 32;
        const int mw = w > 300 ? 300 : w;
        pg_round(MX - mw / 2, 106, mw, 26, 13, ORANGE, ORANGE, 255);
        pg_text_centred(MX, 111, 14, PG_WHITE, message);
    } else {
        snprintf(text, sizeof text, "%lu.%02lu V", (unsigned long)(chip->supply_mv / 1000U), (unsigned long)(chip->supply_mv % 1000U / 10U));
        if (network_ready) {
            snprintf(text2, sizeof text2, "%lu Mbit/s", (unsigned long)net.speed_mbit);
        } else {
            snprintf(text2, sizeof text2, "no network");
        }
        const int w1 = pg_text_width(14, text), w2 = pg_text_width(14, text2);
        const int start = MX - (w1 + w2 + 36) / 2;
        pg_text(start, 110, 14, DIM, text);
        pg_rect(start + w1 + 17, 108, 2, 20, DIM);
        pg_text(start + w1 + 36, 110, 14, DIM, text2);
    }

    if (menu_open) {
        pg_text_centred(MX, 146, 18, PG_WHITE, "Settings");
        pg_text_centred(MX, 186, 11, DIM, "SEND EVERY");
        static const char *const labels[4] = {"5 s", "10 s", "30 s", "60 s"};
        for (int i = 0; i < 4; i++) {
            pill(MX - 162 + i * 78, 206, 70, 38, labels[i], i == interval_index, PG_WHITE);
        }
        pg_text_centred(MX, 262, 11, DIM, "UNIT");
        pill(MX - 78, 282, 70, 38, "C", !fahrenheit, PG_WHITE);
        pill(MX + 8, 282, 70, 38, "F", fahrenheit, PG_WHITE);
    } else {
        const float shown = to_unit(celsius, fahrenheit);
        const int whole = (int)(shown + (shown < 0 ? -0.5f : 0.5f));
        snprintf(text, sizeof text, "%d", whole);
        const float h = whole >= 100 || whole <= -10 ? 100.0f : 128.0f;
        const float right = big_number((float)MX - 8, 146.0f, h, text, over ? ORANGE : PG_WHITE);
        pg_circle(right + 20, 158, 7, DIM, 255); /* the degree sign */
        pg_circle(right + 20, 158, 4.5f, FACE, 255);
        pg_text((int)right + 12, 174, 22, DIM, fahrenheit ? "F" : "C");

        /* The alert limit. */
        round_button(MINUS_X, PILL_CY, false);
        round_button(PLUS_X, PILL_CY, true);
        pg_round(MX - 62, PILL_Y, 124, 48, 24, ORANGE, ORANGE, 255);
        pg_round(MX - 60, PILL_Y + 2, 120, 44, 22, FACE, FACE, 255);
        snprintf(text, sizeof text, "%d", (int)(to_unit((float)alert_c, fahrenheit) + 0.5f));
        pg_text_centred(MX, PILL_CY - 11, 22, ORANGE, text);
        pg_text_centred(MX, 360, 10, DIM, "ALERT LIMIT");
    }
    pg_text_centred(MX, 382, 12, PG_RGB(110, 110, 116), "Azure IoT Hub");
    pg_text(456, 352, 12, MUTED, "Tap the number to switch C and F.");
    pg_text(456, 372, 12, MUTED, "Menu: send interval and unit.");
    pg_show();
}

int pod_main(void)
{
    kg_chip_t chip = {35000, 3300, 0};
    float celsius = 0.0f;
    bool fahrenheit = false, first = true;
    uint32_t sensed = 0, message_at = 0, seen_messages = 0;

    for (;;) {
        const uint32_t now = kg_time_ms();
        if (first || now - sensed >= 500U) {
            sensed = now;
            (void)kg_sensor(KG_SENSOR_CHIP, &chip);
            const float reading = (float)chip.temperature_mc / 1000.0f;
            celsius = first ? reading : celsius + (reading - celsius) * 0.25f; /* smoothed */
            first = false;
        }
        network();
        connection(&chip);
        uint32_t count;
        (void)mqtt_last_message(&count);
        if (count != seen_messages) {
            seen_messages = count;
            message_at = now;
        }
        draw(&chip, celsius, fahrenheit, message_at);
        const pg_touch_t touch = pg_frame(150);
        if (!touch.pressed) {
            continue;
        }
        const int x = touch.x, y = touch.y;
        if (x >= MENU_X - 30 && x < MENU_X + 30 && y >= ICON_Y - 30 && y < ICON_Y + 30) {
            menu_open = !menu_open;
        } else if (menu_open) {
            if (y >= 200 && y < 250 && x >= MX - 166 && x < MX + 150) {
                const int i = (x - (MX - 162)) / 78;
                interval_index = i < 0 ? 0 : i > 3 ? 3 : i;
            } else if (y >= 278 && y < 326) {
                fahrenheit = x >= MX;
            }
        } else if ((x - MINUS_X) * (x - MINUS_X) + (y - PILL_CY) * (y - PILL_CY) <= 34 * 34) {
            alert_c = alert_c > ALERT_MIN ? alert_c - 1 : alert_c;
        } else if ((x - PLUS_X) * (x - PLUS_X) + (y - PILL_CY) * (y - PILL_CY) <= 34 * 34) {
            alert_c = alert_c < ALERT_MAX ? alert_c + 1 : alert_c;
        } else if (x >= MX - 150 && x < MX + 150 && y >= 130 && y < 290) {
            fahrenheit = !fahrenheit;
        }
    }
}
