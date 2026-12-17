/* Chip Monitor: processor temperature, supply and backup battery voltage with history. */
#include <math.h>
#include <stdio.h>

#include "pg.h"

#define HISTORY 120

typedef struct {
    const char *name, *unit;
    uint16_t color;
    float span; /* smallest height of the graph */
    float values[HISTORY];
} track_t;

static track_t tracks[3] = {
    {"PROCESSOR TEMPERATURE", "C", PG_RGB(255, 130, 90), 4.0f, {0}},
    {"SUPPLY VOLTAGE", "V", PG_RGB(90, 220, 255), 0.1f, {0}},
    {"BACKUP BATTERY", "V", PG_RGB(130, 235, 140), 0.2f, {0}},
};
static int count;

static void card(int y, const track_t *t)
{
    char text[24];

    pg_round(16, y, 768, 128, 18, PG_RGB(30, 38, 66), PG_RGB(16, 22, 44), 255);
    pg_text(36, y + 16, 16, PG_RGB(150, 165, 210), t->name);
    if (count == 0) {
        return;
    }
    float now = t->values[count - 1], low = now, high = now;
    for (int i = 0; i < count; i++) {
        low = t->values[i] < low ? t->values[i] : low;
        high = t->values[i] > high ? t->values[i] : high;
    }
    snprintf(text, sizeof text, t->unit[0] == 'C' ? "%.1f" : "%.2f", (double)now);
    pg_text(36, y + 52, 46, PG_WHITE, text);
    pg_text(46 + pg_text_width(46, text), y + 76, 20, t->color, t->unit);

    float mid = (low + high) / 2.0f, span = high - low > t->span ? high - low : t->span;
    float last_x = 0.0f, last_y = 0.0f;
    for (int i = 0; i < count; i++) {
        float x = 300.0f + (float)(HISTORY - count + i) * 3.9f;
        float py = (float)y + 64.0f - (t->values[i] - mid) / span * 92.0f;
        if (i > 0) {
            pg_line(last_x, last_y, x, py, 3.0f, t->color);
        }
        last_x = x;
        last_y = py;
    }
    pg_glow(last_x, last_y, 16.0f, t->color, 200);
    pg_circle(last_x, last_y, 4.0f, PG_WHITE, 255);
}

int pod_main(void)
{
    kg_chip_t chip;
    float smooth[3] = {0};

    for (;;) {
        (void)pg_frame(250);
        if (kg_sensor(KG_SENSOR_CHIP, &chip) == 0) {
            const float now[3] = {(float)chip.temperature_mc / 1000.0f,
                                  (float)chip.supply_mv / 1000.0f,
                                  (float)chip.battery_mv / 1000.0f};
            if (count == HISTORY) {
                for (int i = 0; i < 3; i++) {
                    for (int k = 1; k < HISTORY; k++) {
                        tracks[i].values[k - 1] = tracks[i].values[k];
                    }
                }
                count--;
            }
            for (int i = 0; i < 3; i++) {
                smooth[i] = count == 0 ? now[i] : smooth[i] + (now[i] - smooth[i]) * 0.3f;
                tracks[i].values[count] = smooth[i];
            }
            count++;
        }
        pg_background(PG_RGB(12, 18, 36), PG_RGB(4, 8, 18));
        for (int i = 0; i < 3; i++) {
            card(10 + i * 140, &tracks[i]);
        }
        pg_show();
    }
}
