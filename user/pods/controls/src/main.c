/* Control Pad: shows the joystick and button live, and tests your reaction time. */
#include <stdio.h>

#include "pg.h"

enum { IDLE, WAITING, GO, RESULT, EARLY };

static void key(float x, float y, float r, bool on, const char *label)
{
    pg_circle(x, y, r, on ? PG_BLUE : PG_RAISED, 255);
    pg_text_centred((int)x, (int)y - 8, 16, on ? PG_WHITE : PG_WHITE, label);
}

static void draw(uint32_t pressed, int state, uint32_t result, uint32_t best)
{
    char text[32];

    pg_background(PG_BLACK, PG_BLACK);
    pg_round(16, 14, 388, 404, 24, PG_CARD, PG_CARD, 255);
    pg_text_centred(210, 30, 18, PG_GREY, "Joystick");
    key(210, 118, 40, pressed & KG_CONTROL_UP, "Up");
    key(210, 310, 40, pressed & KG_CONTROL_DOWN, "Down");
    key(114, 214, 40, pressed & KG_CONTROL_LEFT, "Left");
    key(306, 214, 40, pressed & KG_CONTROL_RIGHT, "Right");
    key(210, 214, 36, pressed & KG_CONTROL_SELECT, "OK");
    pg_round(110, 366, 200, 40, 20, pressed & KG_CONTROL_BUTTON ? PG_ORANGE : PG_RAISED,
             pressed & KG_CONTROL_BUTTON ? PG_ORANGE : PG_RAISED, 255);
    pg_text_centred(210, 378, 16, PG_WHITE, "Wakeup button");

    uint16_t top = state == GO ? PG_GREEN : state == WAITING ? PG_RED
                                                                         : PG_CARD;
    uint16_t bottom = state == GO ? PG_GREEN : state == WAITING ? PG_RED
                                                                           : PG_CARD;
    pg_round(420, 14, 364, 404, 24, top, bottom, 255);
    pg_text_centred(602, 30, 18, PG_WHITE, "Reaction test");
    if (state == IDLE) {
        pg_text_centred(602, 180, 24, PG_WHITE, "Press OK");
        pg_text_centred(602, 220, 24, PG_WHITE, "or tap here");
    } else if (state == WAITING) {
        pg_text_centred(602, 190, 44, PG_WHITE, "Wait...");
    } else if (state == GO) {
        pg_text_centred(602, 180, 72, PG_WHITE, "Go!");
    } else if (state == EARLY) {
        pg_text_centred(602, 180, 36, PG_WHITE, "Too soon");
        pg_text_centred(602, 250, 18, PG_WHITE, "Press again");
    } else {
        snprintf(text, sizeof text, "%u", (unsigned)result);
        pg_text_centred(602, 140, 88, PG_WHITE, text);
        pg_text_centred(602, 248, 20, PG_WHITE, "milliseconds");
    }
    if (best != 0) {
        snprintf(text, sizeof text, "Best %u ms", (unsigned)best);
        pg_text_centred(602, 376, 20, PG_GREY, text);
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
