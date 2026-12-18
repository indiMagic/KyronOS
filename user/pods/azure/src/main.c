/* Azure IoT: a thermostat-style dashboard for the chip's temperature that also sends the readings
 * to an Azure IoT Hub over MQTT with TLS, signing in with the board's own certificate. Messages
 * sent from the cloud appear on the dashboard. Tap the big tile to switch between C and F. */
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

/* ---- Connection: network, clock, TLS, MQTT ---- */

enum { CLOUD_WAITING, CLOUD_CONNECTING, CLOUD_ONLINE, CLOUD_RETRY };
static int cloud = CLOUD_WAITING;
static char cloud_note[72] = "waiting for the network";
static kg_net_t net;
static bool network_ready, clock_set;
static bool tls_started, mqtt_started;
static uint32_t retry_at, last_send, sent_count;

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

static void telemetry(const kg_chip_t *chip)
{
    char json[100];
    const long t = chip->temperature_mc;
    const long a = t < 0 ? -t : t;

    snprintf(json, sizeof json, "{\"temperature_c\":%ld.%02ld,\"supply_mv\":%lu,\"uptime_s\":%lu}", t / 1000, a % 1000 / 10,
             (unsigned long)chip->supply_mv, (unsigned long)(kg_time_ms() / 1000U));
    if (mqtt_send(json)) {
        sent_count++;
    }
    last_send = kg_time_ms();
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
            if (now - last_send >= SEND_EVERY_MS) {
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

#define TILE_X 16
#define TILE_Y 16
#define TILE_S 400
#define CX (TILE_X + TILE_S / 2.0f)
#define CY (TILE_Y + TILE_S / 2.0f)
#define HALF 166.0f /* the dial: a rounded square, this far from the centre to its edge */
#define RAD 60.0f
#define GAP 56.0f /* half the opening at the bottom */
#define PI_2 1.5707963f
#define T_MIN 20.0f /* the dial runs from 20 C to 60 C */
#define T_MAX 60.0f

/* Theme: white everywhere, a black dial with an orange level, orange for what is live. */
#define PAGE PG_WHITE
#define INK PG_RGB(24, 24, 26)
#define MUTED PG_RGB(118, 118, 124)
#define LINE PG_RGB(214, 214, 219)
#define TRACK PG_RGB(226, 226, 230)
#define ORANGE PG_RGB(255, 120, 0)
#define CARD_TOP PG_RGB(246, 246, 248)
#define CARD_BOTTOM PG_RGB(238, 238, 241)

static uint16_t mix(uint16_t a, uint16_t b, int part) /* part 0..256 of b */
{
    const int ar = (a >> 11) << 3, ag = ((a >> 5) & 63) << 2, ab = (a & 31) << 3;
    const int br = (b >> 11) << 3, bg = ((b >> 5) & 63) << 2, bb = (b & 31) << 3;

    return PG_RGB(ar + (br - ar) * part / 256, ag + (bg - ag) * part / 256, ab + (bb - ab) * part / 256);
}

static float sine(float x) /* x in 0..pi/2 */
{
    const float x2 = x * x;

    return x * (1.0f - x2 / 6.0f * (1.0f - x2 / 20.0f * (1.0f - x2 / 42.0f * (1.0f - x2 / 72.0f))));
}

/* A point on the dial, "s" pixels along it from the left of the opening, clockwise. */
static void dial_point(float s, float *x, float *y)
{
    static const float inner = HALF - RAD;
    static const float first = HALF - RAD - GAP;
    static const float side = 2.0f * (HALF - RAD);
    static const float arc = PI_2 * RAD;
    /* Pieces: straight (start, direction), then quarter arcs (centre, from-direction, to-direction). */
    if (s < first) {
        *x = CX - GAP - s, *y = CY + HALF;
        return;
    }
    s -= first;
    for (int corner = 0; corner < 4; corner++) {
        static const float cx[4] = {-1, -1, 1, 1}, cy[4] = {1, -1, -1, 1};
        static const float d0x[4] = {0, -1, 0, 1}, d0y[4] = {1, 0, -1, 0};
        static const float d1x[4] = {-1, 0, 1, 0}, d1y[4] = {0, -1, 0, 1};
        if (s < arc) {
            const float u = s / RAD, c = sine(PI_2 - u), n = sine(u);
            *x = CX + cx[corner] * inner + RAD * (c * d0x[corner] + n * d1x[corner]);
            *y = CY + cy[corner] * inner + RAD * (c * d0y[corner] + n * d1y[corner]);
            return;
        }
        s -= arc;
        if (corner < 3) { /* the straight side after the arc: left, top, right */
            if (s < side) {
                static const float sx[3] = {-HALF, 0, HALF}, sy[3] = {0, -HALF, 0};
                if (corner == 0) {
                    *x = CX - HALF, *y = CY + inner - s;
                } else if (corner == 1) {
                    *x = CX - inner + s, *y = CY - HALF;
                } else {
                    *x = CX + HALF, *y = CY - inner + s;
                }
                (void)sx, (void)sy;
                return;
            }
            s -= side;
        }
    }
    *x = CX + inner - s, *y = CY + HALF; /* bottom right, towards the opening */
}

static float dial_length(void)
{
    return 2.0f * (HALF - RAD - GAP) + 4.0f * PI_2 * RAD + 3.0f * 2.0f * (HALF - RAD);
}

static void draw_dial(float fraction, uint16_t track, uint16_t bright)
{
    const float total = dial_length();
    const float lit = fraction * total;
    float px = 0, py = 0, x, y;

    dial_point(0, &px, &py);
    for (float s = 7.0f; s < total + 7.0f; s += 7.0f) {
        const float at = s < total ? s : total;
        dial_point(at, &x, &y);
        pg_line(px, py, x, y, 12.0f, at <= lit ? bright : track);
        px = x, py = y;
    }
    if (fraction > 0.0f) { /* the marker: an orange ring with a white centre */
        dial_point(lit < total ? lit : total, &x, &y);
        pg_circle(x, y, 15.0f, INK, 255);
        pg_circle(x, y, 12.0f, bright, 255);
        pg_circle(x, y, 6.0f, PG_WHITE, 255);
    }
}

static void card(int x, int y, int w, int h, const char *label)
{
    pg_round(x, y + 2, w, h, 28, TRACK, TRACK, 255);
    pg_round(x, y, w, h, 28, LINE, LINE, 255);
    pg_round(x + 1, y + 1, w - 2, h - 2, 27, PG_WHITE, PG_WHITE, 255);
    pg_text(x + 18, y + 18, 14, MUTED, label);
}

static void value_text(int x, int y, int size, uint16_t color, const char *number, int unit_size, const char *unit)
{
    pg_text(x, y, size, color, number);
    pg_text(x + pg_text_width(size, number) + 6, y + size - unit_size, unit_size, MUTED, unit);
}

static void draw(const kg_chip_t *chip, float celsius, bool fahrenheit, uint32_t last_message_at)
{
    char text[64];
    const int warm = (int)((celsius - 32.0f) * 256.0f / 18.0f); /* blue at 32 C and below, orange from 50 C */
    const int heat = warm < 0 ? 0 : warm > 256 ? 256 : warm;
    const uint16_t accent = mix(PG_RGB(255, 172, 56), PG_RGB(255, 96, 0), heat); /* amber to deep orange as it warms */

    pg_background(PAGE, PAGE);

    /* The big tile: white, with a thin outline and a hint of shadow. */
    pg_round(TILE_X, TILE_Y + 3, TILE_S, TILE_S, 64, TRACK, TRACK, 255);
    pg_round(TILE_X, TILE_Y, TILE_S, TILE_S, 64, LINE, LINE, 255);
    pg_round(TILE_X + 1, TILE_Y + 1, TILE_S - 2, TILE_S - 2, 63, PG_WHITE, PG_WHITE, 255);
    float fraction = (celsius - T_MIN) / (T_MAX - T_MIN);
    fraction = fraction < 0.0f ? 0.0f : fraction > 1.0f ? 1.0f : fraction;
    draw_dial(fraction, INK, accent);

    pg_text_centred((int)CX, 92, 14, MUTED, "CHIP TEMPERATURE");
    const float shown = fahrenheit ? celsius * 9.0f / 5.0f + 32.0f : celsius;
    const int tenths = (int)(shown * 10.0f + (shown < 0 ? -0.5f : 0.5f));
    snprintf(text, sizeof text, "%d.%d", tenths / 10, (tenths < 0 ? -tenths : tenths) % 10);
    const int width = pg_text_width(84, text);
    const int left = (int)CX - (width + 36) / 2;
    pg_text(left, 124, 84, INK, text);
    const int ux = left + width + 8; /* the degree sign, then the unit */
    pg_circle((float)ux + 7, 140, 7, INK, 255);
    pg_circle((float)ux + 7, 140, 3.5f, PG_WHITE, 255);
    pg_text(ux, 156, 28, INK, fahrenheit ? "F" : "C");
    pg_text_centred((int)CX, 232, 22, ORANGE, celsius < 40.0f ? "Cool" : celsius < 50.0f ? "Warm" : "Hot");

    if (cloud == CLOUD_ONLINE) {
        const uint32_t ago = (kg_time_ms() - last_send) / 1000U;
        snprintf(text, sizeof text, "Sent %lu - %lus ago", (unsigned long)sent_count, (unsigned long)ago);
    } else {
        snprintf(text, sizeof text, "Not connected");
    }
    pg_text_centred((int)CX, 284, 16, MUTED, text);
    uint32_t count;
    const char *message = mqtt_last_message(&count);
    if (count > 0 && kg_time_ms() - last_message_at < 20000U) { /* a message from the cloud */
        const int w = pg_text_width(16, message) + 40;
        const int mw = w > 300 ? 300 : w;
        pg_round((int)CX - mw / 2, 318, mw, 32, 16, ORANGE, ORANGE, 255);
        pg_text_centred((int)CX, 325, 16, PG_WHITE, message);
    }

    /* The four cards. */
    const int x1 = 432, x2 = 618, y1 = 16, y2 = 226, w = 166, h = 190;

    card(x1, y1, w, h, "SUPPLY");
    snprintf(text, sizeof text, "%lu.%02lu", (unsigned long)(chip->supply_mv / 1000U), (unsigned long)(chip->supply_mv % 1000U / 10U));
    value_text(x1 + 18, y1 + 60, 36, INK, text, 15, "V");
    pg_round(x1 + 18, y1 + h - 44, w - 36, 10, 5, TRACK, TRACK, 255);
    int bar = (int)(((int)chip->supply_mv - 3000) * (w - 36) / 600);
    bar = bar < 10 ? 10 : bar > w - 36 ? w - 36 : bar;
    pg_round(x1 + 18, y1 + h - 44, bar, 10, 5, ORANGE, ORANGE, 255);
    pg_text(x1 + 18, y1 + h - 26, 13, MUTED, "3.0 V       3.6 V");

    card(x2, y1, w, h, "UPTIME");
    const uint32_t up = kg_time_ms() / 1000U;
    if (up >= 3600U) {
        snprintf(text, sizeof text, "%lu:%02lu", (unsigned long)(up / 3600U), (unsigned long)(up / 60U % 60U));
        value_text(x2 + 18, y1 + 60, 36, INK, text, 15, "h");
    } else {
        snprintf(text, sizeof text, "%lu:%02lu", (unsigned long)(up / 60U), (unsigned long)(up % 60U));
        value_text(x2 + 18, y1 + 60, 36, INK, text, 15, "min");
    }
    pg_text(x2 + 18, y1 + h - 30, 15, MUTED, clock_set ? "clock synced" : "clock not set");

    card(x1, y2, w, h, "CLOUD");
    const uint16_t dot = cloud == CLOUD_ONLINE ? PG_GREEN : cloud == CLOUD_RETRY ? PG_RED : ORANGE;
        pg_circle(x1 + 28, y2 + 78, 7, dot, 255);
    pg_text(x1 + 46, y2 + 66, 24, INK, cloud == CLOUD_ONLINE ? "Online" : cloud == CLOUD_RETRY ? "Retry" : "Wait");
    pg_text(x1 + 18, y2 + 112, 14, MUTED, "Azure IoT Hub");
    snprintf(text, sizeof text, "%lu messages", (unsigned long)sent_count);
    pg_text(x1 + 18, y2 + 134, 15, INK, text);
    snprintf(text, sizeof text, "every %lu s", (unsigned long)(SEND_EVERY_MS / 1000U));
    pg_text(x1 + 18, y2 + 156, 14, MUTED, text);

    card(x2, y2, w, h, "ETHERNET");
    if (network_ready) {
        snprintf(text, sizeof text, "%lu", (unsigned long)net.speed_mbit);
        value_text(x2 + 18, y2 + 60, 36, INK, text, 14, "Mbit/s");
        snprintf(text, sizeof text, "%u.%u.%u.%u", (unsigned)(net.ip & 255U), (unsigned)((net.ip >> 8) & 255U),
                 (unsigned)((net.ip >> 16) & 255U), (unsigned)(net.ip >> 24));
        pg_text(x2 + 18, y2 + 130, 14, INK, text);
        pg_text(x2 + 18, y2 + 154, 14, MUTED, "from DHCP");
    } else {
        pg_text(x2 + 18, y2 + 64, 22, ORANGE, net.state == KG_NET_LINK ? "No address" : "No cable");
    }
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
            celsius = first ? reading : celsius + (reading - celsius) * 0.25f; /* smoothed, so the dial glides */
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
        if (touch.pressed && touch.x >= TILE_X && touch.x < TILE_X + TILE_S && touch.y >= TILE_Y && touch.y < TILE_Y + TILE_S) {
            fahrenheit = !fahrenheit;
        }
    }
}
