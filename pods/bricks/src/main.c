/* Brick Burst: keep the ball up with the paddle and clear the wall. */
#include <math.h>
#include <stdio.h>

#include "pg.h"

#define COLS 10
#define ROWS 5
#define BRICK_W 74
#define BRICK_H 24
#define WALL_X 13
#define WALL_Y 52
#define PADDLE_Y 396
#define RADIUS 9.0f
#define SPARKS 60

static const uint16_t colors[ROWS][2] = {
    {PG_RGB(255, 110, 130), PG_RGB(210, 40, 80)},  {PG_RGB(255, 180, 80), PG_RGB(225, 110, 20)},
    {PG_RGB(255, 235, 100), PG_RGB(215, 170, 10)}, {PG_RGB(100, 235, 150), PG_RGB(20, 160, 90)},
    {PG_RGB(100, 190, 255), PG_RGB(30, 100, 220)},
};

static struct { float x, y, vx, vy; int life; uint16_t color; } sparks[SPARKS];
static bool wall[ROWS][COLS];
static float bx, by, vx, vy, paddle = 400.0f, paddle_w = 130.0f, speed = 6.0f;
static int score, lives, level, left;
static bool moving;

static void build_wall(void)
{
    for (int r = 0; r < ROWS; r++) {
        for (int c = 0; c < COLS; c++) {
            wall[r][c] = true;
        }
    }
    left = ROWS * COLS;
}

static void new_game(void)
{
    score = 0;
    lives = 3;
    level = 1;
    speed = 6.0f;
    moving = false;
    build_wall();
}

static void burst(float x, float y, uint16_t color)
{
    int made = 0;
    for (int i = 0; i < SPARKS && made < 12; i++) {
        if (sparks[i].life <= 0) {
            sparks[i].x = x;
            sparks[i].y = y;
            sparks[i].vx = ((float)pg_random(100) - 50.0f) / 12.0f;
            sparks[i].vy = ((float)pg_random(100) - 60.0f) / 12.0f;
            sparks[i].life = 18;
            sparks[i].color = color;
            made++;
        }
    }
}

static void step(void)
{
    bx += vx;
    by += vy;
    if (bx < RADIUS || bx > PG_W - RADIUS) {
        vx = -vx;
        bx += vx;
    }
    if (by < 40.0f + RADIUS) {
        vy = fabsf(vy);
    }
    if (vy > 0 && by + RADIUS >= PADDLE_Y && by < PADDLE_Y + 14 && fabsf(bx - paddle) < paddle_w / 2 + RADIUS) {
        /* The further from the middle, the flatter the bounce. */
        float a = (bx - paddle) / (paddle_w / 2 + RADIUS) * 1.1f;
        vx = speed * sinf(a);
        vy = -speed * cosf(a);
    }
    for (int r = 0; r < ROWS; r++) {
        for (int c = 0; c < COLS; c++) {
            float x = (float)(WALL_X + c * (BRICK_W + 4)), y = (float)(WALL_Y + r * (BRICK_H + 4));
            if (!wall[r][c] || bx + RADIUS < x || bx - RADIUS > x + BRICK_W || by + RADIUS < y ||
                by - RADIUS > y + BRICK_H) {
                continue;
            }
            wall[r][c] = false;
            left--;
            score += (ROWS - r) * 10;
            burst(x + BRICK_W / 2.0f, y + BRICK_H / 2.0f, colors[r][0]);
            if (bx < x || bx > x + BRICK_W) {
                vx = -vx;
            } else {
                vy = -vy;
            }
            return;
        }
    }
    if (by > PG_H + RADIUS) {
        lives--;
        moving = false;
    }
}

static void draw(void)
{
    char text[32];

    pg_background(PG_RGB(20, 14, 48), PG_RGB(4, 6, 20));
    pg_round(0, 0, PG_W, 40, 0, PG_RGB(40, 32, 80), PG_RGB(28, 22, 60), 255);
    snprintf(text, sizeof text, "SCORE %d", score);
    pg_text(16, 11, 18, PG_WHITE, text);
    snprintf(text, sizeof text, "LEVEL %d", level);
    pg_text_centred(400, 11, 18, PG_RGB(160, 170, 230), text);
    for (int i = 0; i < lives; i++) {
        pg_circle(PG_W - 24.0f - (float)i * 26.0f, 20.0f, 8.0f, PG_RGB(255, 90, 120), 255);
    }
    for (int r = 0; r < ROWS; r++) {
        for (int c = 0; c < COLS; c++) {
            if (wall[r][c]) {
                int x = WALL_X + c * (BRICK_W + 4), y = WALL_Y + r * (BRICK_H + 4);
                pg_round(x, y, BRICK_W, BRICK_H, 7, colors[r][0], colors[r][1], 255);
                pg_round(x + 5, y + 3, BRICK_W - 10, 6, 3, PG_WHITE, PG_WHITE, 70);
            }
        }
    }
    for (int i = 0; i < SPARKS; i++) {
        if (sparks[i].life > 0) {
            sparks[i].life--;
            sparks[i].x += sparks[i].vx;
            sparks[i].y += sparks[i].vy;
            sparks[i].vy += 0.25f;
            pg_circle(sparks[i].x, sparks[i].y, 1.0f + (float)sparks[i].life / 7.0f, sparks[i].color,
                      sparks[i].life * 14);
        }
    }
    pg_glow(paddle, PADDLE_Y + 8.0f, paddle_w * 0.6f, PG_RGB(60, 200, 255), 90);
    pg_round((int)(paddle - paddle_w / 2), PADDLE_Y, (int)paddle_w, 16, 8, PG_RGB(170, 240, 255),
             PG_RGB(30, 140, 220), 255);
    pg_glow(bx, by, 26.0f, PG_RGB(255, 240, 180), 170);
    pg_circle(bx, by, RADIUS, PG_RGB(255, 250, 225), 255);

    if (lives == 0) {
        pg_round(200, 170, 400, 120, 22, PG_RGB(60, 30, 80), PG_RGB(30, 16, 46), 235);
        pg_text_centred(400, 192, 40, PG_WHITE, "GAME OVER");
        pg_text_centred(400, 254, 18, PG_RGB(190, 180, 230), "TAP TO PLAY AGAIN");
    } else if (!moving) {
        pg_text_centred(400, 290, 22, PG_RGB(190, 200, 255), "TAP TO LAUNCH");
    }
    pg_show();
}

int pod_main(void)
{
    new_game();
    for (;;) {
        pg_touch_t t = pg_frame(20);
        if (t.down) {
            float half = paddle_w / 2;
            paddle = (float)t.x < half ? half : (float)t.x > PG_W - half ? PG_W - half : (float)t.x;
        }
        if (t.pressed && lives == 0) {
            new_game();
        } else if (t.pressed && !moving) {
            moving = true;
            vx = speed * 0.45f;
            vy = -speed * 0.89f;
        }
        if (moving) {
            step();
            step();
            if (left == 0) {
                level++;
                speed += 0.7f;
                moving = false;
                build_wall();
            }
        }
        if (!moving) {
            bx = paddle;
            by = PADDLE_Y - RADIUS - 1;
        }
        draw();
    }
}
