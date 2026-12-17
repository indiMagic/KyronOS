/* Control Pad: shows the joystick and button live, and tests your reaction time. */
#include <stdio.h>

#include "pg.h"

enum { IDLE, WAITING, GO, RESULT, EARLY };

static void key(float x, float y, float r, bool on, const char *label)
{
    if (on) {
        pg_glow(x, y, r * 2.0f, PG_RGB(80, 230, 200), 160);
    }
    pg_circle(x, y, r, on ? PG_RGB(90, 240, 205) : PG_RGB(52, 60, 100), 255);
    pg_text_centred((int)x, (int)y - 8, 16, on ? PG_RGB(10, 40, 40) : PG_RGB(170, 180, 220), label);
}

static void draw(uint32_t pressed, int state, uint32_t result, uint32_t best)
{
    char text[32];

    pg_background(PG_RGB(22, 24, 48), PG_RGB(6, 8, 20));
    pg_round(16, 14, 388, 404, 24, PG_RGB(32, 36, 70), PG_RGB(18, 20, 44), 255);
    pg_text_centred(210, 30, 18, PG_RGB(150, 160, 210), "JOYSTICK");
    key(210, 118, 40, pressed & KG_CONTROL_UP, "UP");
    key(210, 310, 40, pressed & KG_CONTROL_DOWN, "DOWN");
    key(114, 214, 40, pressed & KG_CONTROL_LEFT, "LEFT");
    key(306, 214, 40, pressed & KG_CONTROL_RIGHT, "RIGHT");
    key(210, 214, 36, pressed & KG_CONTROL_SELECT, "SEL");
    pg_round(110, 366, 200, 40, 20, pressed & KG_CONTROL_BUTTON ? PG_RGB(255, 190, 80) : PG_RGB(52, 60, 100),
             pressed & KG_CONTROL_BUTTON ? PG_RGB(225, 110, 30) : PG_RGB(40, 46, 80), 255);
    pg_text_centred(210, 378, 16, PG_WHITE, "WAKEUP BUTTON");

    uint16_t top = state == GO ? PG_RGB(60, 220, 130) : state == WAITING ? PG_RGB(200, 60, 80)
                                                                         : PG_RGB(44, 50, 96);
    uint16_t bottom = state == GO ? PG_RGB(20, 140, 80) : state == WAITING ? PG_RGB(120, 24, 50)
                                                                           : PG_RGB(22, 26, 56);
    pg_round(420, 14, 364, 404, 24, top, bottom, 255);
    pg_text_centred(602, 30, 18, PG_WHITE, "REACTION TEST");
    if (state == IDLE) {
        pg_text_centred(602, 180, 24, PG_WHITE, "PRESS SEL");
        pg_text_centred(602, 220, 24, PG_WHITE, "OR TAP HERE");
    } else if (state == WAITING) {
        pg_text_centred(602, 190, 44, PG_WHITE, "WAIT...");
    } else if (state == GO) {
        pg_text_centred(602, 180, 72, PG_WHITE, "GO!");
    } else if (state == EARLY) {
        pg_text_centred(602, 180, 36, PG_WHITE, "TOO SOON");
        pg_text_centred(602, 250, 18, PG_WHITE, "PRESS AGAIN");
    } else {
        snprintf(text, sizeof text, "%u", (unsigned)result);
        pg_text_centred(602, 140, 88, PG_WHITE, text);
        pg_text_centred(602, 248, 20, PG_WHITE, "MILLISECONDS");
    }
    if (best != 0) {
        snprintf(text, sizeof text, "BEST %u MS", (unsigned)best);
        pg_text_centred(602, 376, 20, PG_RGB(180, 230, 220), text);
    }
    pg_show();
}

int pod_main(void)
{
    kg_controls_t controls = {0};
    uint32_t before = 0, go_at = 0, result = 0, best = 0;
    int state = IDLE;

    for (;;) {
        pg_touch_t t = pg_frame(10);
        if (kg_sensor(KG_SENSOR_CONTROLS, &controls) != 0) {
            controls.pressed = 0;
        }
        /* Anything newly pushed, or a tap on the test panel, counts as "hit". */
        uint32_t fresh = controls.pressed & ~before;
        bool hit = fresh != 0 || (t.pressed && t.x >= 420);
        bool changed = controls.pressed != before;
        before = controls.pressed;

        if (state == GO && hit) {
            result = kg_time_ms() - go_at;
            best = best == 0 || result < best ? result : best;
            state = RESULT;
            changed = true;
        } else if (state == WAITING && hit) {
            state = EARLY;
            changed = true;
        } else if (state != WAITING && state != GO && ((fresh & KG_CONTROL_SELECT) || (t.pressed && t.x >= 420))) {
            state = WAITING;
            go_at = kg_time_ms() + 1500U + pg_random(3000);
            changed = true;
        } else if (state == WAITING && (int32_t)(kg_time_ms() - go_at) >= 0) {
            state = GO;
            go_at = kg_time_ms();
            changed = true;
        }
        static bool drawn;
        if (changed || !drawn) {
            drawn = true;
            draw(controls.pressed, state, result, best);
        }
    }
}
