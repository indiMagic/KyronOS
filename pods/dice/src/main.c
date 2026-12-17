/* Dice: tap to roll two dice. */
#include <stdio.h>

#include "pg.h"

#define SIDE 190
#define GAP 80
#define ROLL_FRAMES 18

static void die(int x, int y, int value)
{
    /* Which of the nine spots (row by row) each value shows. */
    static const unsigned spots[7] = {0, 0x010, 0x101, 0x111, 0x145, 0x155, 0x16D};

    pg_round(x, y, SIDE, SIDE, 30, PG_WHITE, PG_WHITE, 255);
    for (int i = 0; i < 9; i++) {
        if (spots[value] & (1U << i)) {
            pg_circle((float)(x + 45 + (i % 3) * 50), (float)(y + 45 + (i / 3) * 50), 19.0f,
                      value == 1 ? PG_RED : PG_BLACK, 255);
        }
    }
}

int pod_main(void)
{
    int a = 3, b = 5, rolling = 0, rolls = 0;
    char line[32];

    for (;;) {
        const pg_touch_t touch = pg_frame(50);
        if (touch.pressed && rolling == 0) {
            rolling = ROLL_FRAMES;
        }
        if (rolling > 0) {
            a = 1 + (int)pg_random(6);
            b = 1 + (int)pg_random(6);
            if (--rolling == 0) {
                rolls++;
            }
        }
        pg_background(PG_BLACK, PG_BLACK);
        die((PG_W - GAP) / 2 - SIDE, 70, a);
        die((PG_W + GAP) / 2, 70, b);
        if (rolling > 0) {
            pg_text_centred(PG_W / 2, 310, 34, PG_GREY, "Rolling...");
        } else {
            snprintf(line, sizeof line, "Total %d", a + b);
            pg_text_centred(PG_W / 2, 310, 34, PG_WHITE, line);
        }
        snprintf(line, sizeof line, rolls == 0 ? "Tap to roll" : "Roll %d", rolls);
        pg_text_centred(PG_W / 2, 375, 18, PG_GREY, line);
        pg_show();
    }
}
