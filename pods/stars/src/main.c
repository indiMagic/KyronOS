/* Star Dodge: slide your finger to fly between falling rocks and catch the stars. */
#include <math.h>
#include <stdio.h>

#include "pg.h"

#define ROCKS 9
#define DUST 50
#define SHIP_Y 370.0f

static struct { float x, y, r, v; } rocks[ROCKS], star;
static struct { float x, y, v; } dust[DUST];
static float ship = 400.0f;
static int score, best, ticks;
static bool alive, started;

static float any(int limit) { return (float)pg_random((uint32_t)limit); }

static void drop_rock(int i, float y)
{
    rocks[i].x = 20.0f + any(760);
    rocks[i].y = y;
    rocks[i].r = 16.0f + any(18);
    rocks[i].v = 3.0f + any(30) / 10.0f;
}

static void drop_star(void)
{
    star.x = 40.0f + any(720);
    star.y = -200.0f - any(300);
    star.v = 3.0f;
}

static void new_game(void)
{
    for (int i = 0; i < ROCKS; i++) {
        drop_rock(i, -60.0f - (float)i * 70.0f);
    }
    drop_star();
    score = ticks = 0;
    alive = true;
    started = false;
}

static bool hits(float x, float y, float r)
{
    float dx = x - ship, dy = y - SHIP_Y;
    return dx * dx + dy * dy < r * r;
}

static void step(void)
{
    float faster = 1.0f + (float)ticks / 1500.0f;

    ticks++;
    if (ticks % 30 == 0) {
        score++;
    }
    for (int i = 0; i < ROCKS; i++) {
        rocks[i].y += rocks[i].v * faster;
        if (hits(rocks[i].x, rocks[i].y, rocks[i].r + 14.0f)) {
            alive = false;
            best = score > best ? score : best;
        }
        if (rocks[i].y > PG_H + 40) {
            drop_rock(i, -40.0f - any(120));
        }
    }
    star.y += star.v * faster;
    if (hits(star.x, star.y, 34.0f)) {
        score += 10;
        drop_star();
    } else if (star.y > PG_H + 40) {
        drop_star();
    }
}

static void draw(void)
{
    char text[32];

    pg_background(PG_RGB(4, 4, 18), PG_RGB(26, 12, 52));
    for (int i = 0; i < DUST; i++) {
        pg_rect((int)dust[i].x, (int)dust[i].y, 2, 2 + (int)dust[i].v, PG_RGB(150, 160, 210));
    }
    for (int i = 0; i < ROCKS; i++) {
        float x = rocks[i].x, y = rocks[i].y, r = rocks[i].r;
        pg_circle(x, y, r, PG_RGB(120, 92, 100), 255);
        pg_circle(x - r * 0.2f, y - r * 0.2f, r * 0.68f, PG_RGB(158, 124, 126), 255);
        pg_circle(x + r * 0.3f, y + r * 0.25f, r * 0.22f, PG_RGB(90, 68, 80), 255);
        pg_circle(x - r * 0.35f, y - r * 0.1f, r * 0.16f, PG_RGB(100, 76, 88), 255);
    }
    pg_glow(star.x, star.y, 40.0f, PG_RGB(255, 210, 60), 190);
    for (int i = 0; i < 5; i++) {
        float a = (float)i * 1.2566371f;
        pg_line(star.x, star.y, star.x + sinf(a) * 16.0f, star.y - cosf(a) * 16.0f, 7.0f,
                PG_RGB(255, 235, 130));
    }
    float flame = 14.0f + (float)(ticks % 6);
    pg_glow(ship, SHIP_Y + 24.0f, flame + 12.0f, PG_RGB(255, 130, 40), 210);
    pg_line(ship, SHIP_Y + 14.0f, ship, SHIP_Y + 14.0f + flame, 8.0f, PG_RGB(255, 190, 80));
    pg_line(ship, SHIP_Y - 22.0f, ship - 22.0f, SHIP_Y + 16.0f, 10.0f, PG_RGB(80, 220, 255));
    pg_line(ship, SHIP_Y - 22.0f, ship + 22.0f, SHIP_Y + 16.0f, 10.0f, PG_RGB(80, 220, 255));
    pg_line(ship - 22.0f, SHIP_Y + 16.0f, ship + 22.0f, SHIP_Y + 16.0f, 10.0f, PG_RGB(40, 150, 220));
    pg_circle(ship, SHIP_Y + 1.0f, 9.0f, PG_RGB(230, 250, 255), 255);

    snprintf(text, sizeof text, "SCORE %d", score);
    pg_text(16, 14, 22, PG_WHITE, text);
    snprintf(text, sizeof text, "BEST %d", best);
    pg_text(PG_W - 16 - pg_text_width(22, text), 14, 22, PG_RGB(190, 170, 255), text);
    if (!alive || !started) {
        pg_round(180, 140, 440, 160, 24, PG_RGB(54, 34, 96), PG_RGB(24, 14, 52), 235);
        pg_text_centred(400, 166, 40, PG_WHITE, alive ? "STAR DODGE" : "GAME OVER");
        pg_text_centred(400, 230, 18, PG_RGB(200, 190, 250), "SLIDE TO STEER");
        pg_text_centred(400, 262, 16, PG_RGB(150, 140, 200), alive ? "TAP TO START" : "TAP TO PLAY AGAIN");
    }
    pg_show();
}

int pod_main(void)
{
    uint32_t over_at = 0;

    for (int i = 0; i < DUST; i++) {
        dust[i].x = any(PG_W);
        dust[i].y = any(PG_H);
        dust[i].v = 1.0f + any(4);
    }
    new_game();
    for (;;) {
        pg_touch_t t = pg_frame(25);
        for (int i = 0; i < DUST; i++) {
            dust[i].y += dust[i].v;
            if (dust[i].y > PG_H) {
                dust[i].y = 0.0f;
                dust[i].x = any(PG_W);
            }
        }
        if (t.pressed && !alive && kg_time_ms() - over_at > 600U) {
            new_game();
        } else if (t.pressed && alive) {
            started = true;
        }
        if (alive && started) {
            if (t.down) {
                float x = (float)t.x < 24.0f ? 24.0f : (float)t.x > PG_W - 24.0f ? PG_W - 24.0f : (float)t.x;
                ship += (x - ship) * 0.35f;
            }
            step();
            if (!alive) {
                over_at = kg_time_ms();
            }
        }
        draw();
    }
}
