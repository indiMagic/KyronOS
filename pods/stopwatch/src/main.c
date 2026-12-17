/* Stopwatch with a sweep dial and lap times. */
#include <math.h>
#include <stdio.h>

#include "pg.h"

#define LAPS 6
#define DIAL_X 220.0f
#define DIAL_Y 216.0f

static uint32_t laps[LAPS], lap_count, banked, started_at;
static bool running;

static uint32_t elapsed(void) { return banked + (running ? kg_time_ms() - started_at : 0U); }

static void format(char *text, size_t size, uint32_t ms)
{
    snprintf(text, size, "%02u:%02u.%02u", (unsigned)(ms / 60000U % 100U),
             (unsigned)(ms / 1000U % 60U), (unsigned)(ms / 10U % 100U));
}

static void button(int x, int w, uint16_t top, uint16_t bottom, const char *label)
{
    pg_round(x, 344, w, 68, 20, top, bottom, 255);
    pg_text_centred(x + w / 2, 366, 24, PG_WHITE, label);
}

static void draw(void)
{
    char text[32], time[16];
    uint32_t ms = elapsed();

    pg_background(PG_RGB(22, 26, 52), PG_RGB(6, 8, 20));
    pg_glow(DIAL_X, DIAL_Y, 215.0f, PG_RGB(40, 90, 200), 80);
    pg_circle(DIAL_X, DIAL_Y, 180.0f, PG_RGB(20, 26, 52), 255);
    float sweep = (float)(ms % 60000U) / 60000.0f;
    for (int i = 0; i < 60; i++) {
        float a = (float)i * 0.10471976f, s = sinf(a), c = -cosf(a);
        float inner = i % 5 == 0 ? 146.0f : 160.0f;
        uint16_t color = (float)i / 60.0f <= sweep && ms > 0 ? PG_RGB(80, 230, 210)
                                                             : PG_RGB(80, 90, 130);
        pg_line(DIAL_X + s * inner, DIAL_Y + c * inner, DIAL_X + s * 170.0f, DIAL_Y + c * 170.0f,
                i % 5 == 0 ? 5.0f : 3.0f, color);
    }
    float a = sweep * 6.2831853f;
    float hx = DIAL_X + sinf(a) * 138.0f, hy = DIAL_Y - cosf(a) * 138.0f;
    pg_glow(hx, hy, 22.0f, PG_RGB(255, 120, 90), 180);
    pg_circle(hx, hy, 9.0f, PG_RGB(255, 140, 110), 255);
    format(time, sizeof time, ms);
    pg_text_centred((int)DIAL_X, 194, 44, PG_WHITE, time);

    pg_round(440, 20, 340, 308, 20, PG_RGB(34, 42, 76), PG_RGB(20, 26, 50), 255);
    pg_text_centred(610, 36, 20, PG_RGB(140, 160, 220), "LAPS");
    for (uint32_t i = 0; i < LAPS && i < lap_count; i++) {
        uint32_t n = lap_count - i;
        format(time, sizeof time, laps[(n - 1U) % LAPS]);
        snprintf(text, sizeof text, "%u", (unsigned)n);
        pg_text(466, 76 + (int)i * 40, 22, PG_RGB(140, 160, 220), text);
        pg_text(754 - pg_text_width(24, time), 75 + (int)i * 40, 24, PG_WHITE, time);
    }
    if (running) {
        button(440, 165, PG_RGB(255, 110, 100), PG_RGB(200, 45, 60), "STOP");
        button(615, 165, PG_RGB(110, 130, 200), PG_RGB(60, 74, 140), "LAP");
    } else {
        button(440, 165, PG_RGB(70, 220, 140), PG_RGB(25, 150, 95), "START");
        button(615, 165, PG_RGB(110, 130, 200), PG_RGB(60, 74, 140), "RESET");
    }
    pg_show();
}

int pod_main(void)
{
    for (;;) {
        pg_touch_t t = pg_frame(40);
        if (t.pressed && t.y >= 344 && t.x >= 440) {
            if (t.x < 610) {
                if (running) {
                    banked = elapsed();
                } else {
                    started_at = kg_time_ms();
                }
                running = !running;
            } else if (running) {
                laps[lap_count % LAPS] = elapsed();
                lap_count++;
            } else {
                banked = 0;
                lap_count = 0;
            }
        }
        draw();
    }
}
