/* Neon Trail: steer the light, collect orbs, do not cross your own trail.
 * Tap to the side you want to turn towards. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "pg.h"

#define CELL 24
#define COLS 33
#define ROWS 16
#define LEFT 4
#define TOP 44
#define MAX (COLS * ROWS)

static struct { int8_t x, y; } body[MAX]; /* body[0] is the head */
static int length, dx, dy, food_x, food_y, score, best, ticks;
static bool alive, started;

static bool on_body(int x, int y, int count)
{
    for (int i = 0; i < count; i++) {
        if (body[i].x == x && body[i].y == y) {
            return true;
        }
    }
    return false;
}

static void place_food(void)
{
    do {
        food_x = (int)pg_random(COLS);
        food_y = (int)pg_random(ROWS);
    } while (on_body(food_x, food_y, length));
}

static void new_game(void)
{
    length = 4;
    dx = 1;
    dy = 0;
    score = 0;
    for (int i = 0; i < length; i++) {
        body[i].x = (int8_t)(8 - i);
        body[i].y = ROWS / 2;
    }
    alive = true;
    started = false;
    place_food();
}

static float cx(int x) { return (float)(LEFT + x * CELL) + CELL / 2.0f; }
static float cy(int y) { return (float)(TOP + y * CELL) + CELL / 2.0f; }

static void step(void)
{
    int x = body[0].x + dx, y = body[0].y + dy;

    if (x < 0 || y < 0 || x >= COLS || y >= ROWS || on_body(x, y, length - 1)) {
        alive = false;
        best = score > best ? score : best;
        return;
    }
    bool eats = x == food_x && y == food_y;
    if (eats && length < MAX) {
        length++;
        score += 10;
    }
    for (int i = length - 1; i > 0; i--) {
        body[i] = body[i - 1];
    }
    body[0].x = (int8_t)x;
    body[0].y = (int8_t)y;
    if (eats) {
        place_food();
    }
}

static void draw(void)
{
    char text[32];

    pg_background(PG_RGB(6, 18, 30), PG_RGB(2, 6, 14));
    snprintf(text, sizeof text, "SCORE %d", score);
    pg_text(16, 12, 20, PG_WHITE, text);
    snprintf(text, sizeof text, "BEST %d", best);
    pg_text(PG_W - 16 - pg_text_width(20, text), 12, 20, PG_RGB(120, 200, 190), text);
    pg_round(LEFT - 2, TOP - 2, COLS * CELL + 4, ROWS * CELL + 4, 10, PG_RGB(12, 34, 48),
             PG_RGB(8, 22, 34), 255);
    for (int y = 0; y < ROWS; y++) {
        for (int x = 0; x < COLS; x++) {
            pg_rect((int)cx(x), (int)cy(y), 2, 2, PG_RGB(40, 80, 96));
        }
    }

    float pulse = 1.0f + 0.15f * sinf((float)ticks / 4.0f);
    pg_glow(cx(food_x), cy(food_y), 30.0f * pulse, PG_RGB(255, 80, 190), 200);
    pg_circle(cx(food_x), cy(food_y), 8.0f * pulse, PG_RGB(255, 190, 230), 255);

    for (int i = length - 1; i >= 0; i--) {
        int g = 255 - (i * 150) / length;
        uint16_t color = PG_RGB(30, g, 255 - g / 3);
        if (i % 2 == 0) {
            pg_glow(cx(body[i].x), cy(body[i].y), 20.0f, color, 110);
        }
        if (i > 0) {
            pg_line(cx(body[i].x), cy(body[i].y), cx(body[i - 1].x), cy(body[i - 1].y), 15.0f, color);
        }
    }
    pg_circle(cx(body[0].x), cy(body[0].y), 11.0f, PG_RGB(200, 255, 245), 255);

    if (!alive || !started) {
        pg_round(180, 150, 440, 140, 22, PG_RGB(20, 60, 80), PG_RGB(8, 28, 44), 230);
        pg_text_centred(400, 176, 38, PG_WHITE, alive ? "NEON TRAIL" : "CRASHED");
        pg_text_centred(400, 236, 18, PG_RGB(160, 230, 220), "TAP A SIDE TO TURN");
        pg_text_centred(400, 262, 16, PG_RGB(120, 170, 180), alive ? "TAP TO START" : "TAP TO PLAY AGAIN");
    }
    pg_show();
}

int pod_main(void)
{
    int wait = 0, turn_x = 0, turn_y = 0;

    new_game();
    for (;;) {
        pg_touch_t t = pg_frame(30);
        ticks++;
        if (t.pressed) {
            if (!alive) {
                new_game();
            } else if (!started) {
                started = true;
            } else if (dx != 0) {
                turn_y = (float)t.y < cy(body[0].y) ? -1 : 1;
                turn_x = 0;
            } else {
                turn_x = (float)t.x < cx(body[0].x) ? -1 : 1;
                turn_y = 0;
            }
        }
        int period = length > 40 ? 3 : length > 15 ? 4 : 5;
        if (alive && started && ++wait >= period) {
            wait = 0;
            if (turn_x || turn_y) {
                dx = turn_x;
                dy = turn_y;
                turn_x = turn_y = 0;
            }
            step();
        }
        draw();
    }
}
