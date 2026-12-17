/* Memory Match: turn over two cards and find all the pairs. */
#include <stdio.h>

#include "pg.h"

#define COLS 6
#define ROWS 3
#define CARDS (COLS * ROWS)
#define CARD_W 116
#define CARD_H 116
#define LEFT 37
#define TOP 56

static uint8_t face[CARDS];
static bool open[CARDS], found[CARDS];
static int first, second, moves, pairs;
static uint32_t hide_at;

static void deal(void)
{
    for (int i = 0; i < CARDS; i++) {
        face[i] = (uint8_t)(i / 2);
        open[i] = found[i] = false;
    }
    for (int i = CARDS - 1; i > 0; i--) {
        int j = (int)pg_random((uint32_t)i + 1U);
        uint8_t swap = face[i];
        face[i] = face[j];
        face[j] = swap;
    }
    first = second = -1;
    moves = pairs = 0;
}

static void polygon(float cx, float cy, const int8_t (*p)[2], int n, uint16_t color)
{
    for (int i = 0; i < n; i++) {
        const int8_t *a = p[i], *b = p[(i + 1) % n];
        pg_line(cx + a[0], cy + a[1], cx + b[0], cy + b[1], 9.0f, color);
    }
}

static void symbol(int kind, float cx, float cy, uint16_t back)
{
    static const int8_t square[][2] = {{-26, -26}, {26, -26}, {26, 26}, {-26, 26}};
    static const int8_t diamond[][2] = {{0, -34}, {28, 0}, {0, 34}, {-28, 0}};
    static const int8_t triangle[][2] = {{0, -30}, {32, 26}, {-32, 26}};
    static const int8_t star[][2] = {{0, -34}, {8, -11}, {32, -10}, {13, 5},  {20, 28},
                                     {0, 14},  {-20, 28}, {-13, 5}, {-32, -10}, {-8, -11}};
    static const int8_t bolt[][2] = {{8, -34}, {-20, 6}, {-2, 6}, {-8, 34}, {20, -6}, {2, -6}};

    switch (kind) {
    case 0: pg_circle(cx, cy, 30.0f, PG_RGB(230, 60, 80), 255); break;
    case 1:
        pg_circle(cx, cy, 32.0f, PG_RGB(40, 130, 230), 255);
        pg_circle(cx, cy, 18.0f, back, 255);
        break;
    case 2: polygon(cx, cy, square, 4, PG_RGB(30, 170, 90)); break;
    case 3: polygon(cx, cy, diamond, 4, PG_RGB(140, 80, 220)); break;
    case 4: polygon(cx, cy, triangle, 3, PG_RGB(240, 130, 20)); break;
    case 5: polygon(cx, cy, star, 10, PG_RGB(220, 165, 0)); break;
    case 6:
        pg_line(cx - 30, cy, cx + 30, cy, 18.0f, PG_RGB(0, 160, 170));
        pg_line(cx, cy - 30, cx, cy + 30, 18.0f, PG_RGB(0, 160, 170));
        break;
    case 7: polygon(cx, cy, bolt, 6, PG_RGB(230, 70, 170)); break;
    default:
        pg_circle(cx, cy - 20, 14.0f, PG_RGB(60, 60, 90), 255);
        pg_circle(cx - 21, cy + 16, 14.0f, PG_RGB(60, 60, 90), 255);
        pg_circle(cx + 21, cy + 16, 14.0f, PG_RGB(60, 60, 90), 255);
        break;
    }
}

static void draw(void)
{
    char text[32];

    pg_background(PG_RGB(8, 54, 66), PG_RGB(4, 18, 30));
    snprintf(text, sizeof text, "MOVES %d", moves);
    pg_text(LEFT, 18, 22, PG_WHITE, text);
    snprintf(text, sizeof text, "PAIRS %d/%d", pairs, CARDS / 2);
    pg_text(PG_W - LEFT - pg_text_width(22, text), 18, 22, PG_RGB(140, 230, 220), text);
    for (int i = 0; i < CARDS; i++) {
        int x = LEFT + (i % COLS) * (CARD_W + 6), y = TOP + (i / COLS) * (CARD_H + 6);
        if (open[i] || found[i]) {
            uint16_t back = found[i] ? PG_RGB(200, 245, 215) : PG_RGB(250, 248, 240);
            pg_round(x, y, CARD_W, CARD_H, 16, back, back, 255);
            symbol(face[i], (float)(x + CARD_W / 2), (float)(y + CARD_H / 2), back);
        } else {
            pg_round(x, y, CARD_W, CARD_H, 16, PG_RGB(60, 190, 190), PG_RGB(20, 100, 130), 255);
            pg_circle((float)(x + CARD_W / 2), (float)(y + CARD_H / 2), 24.0f, PG_WHITE, 50);
            pg_circle((float)(x + CARD_W / 2), (float)(y + CARD_H / 2), 12.0f, PG_WHITE, 90);
        }
    }
    if (pairs == CARDS / 2) {
        pg_round(190, 150, 420, 150, 24, PG_RGB(20, 90, 100), PG_RGB(8, 40, 56), 240);
        pg_text_centred(400, 176, 42, PG_WHITE, "WELL DONE!");
        pg_text_centred(400, 252, 18, PG_RGB(160, 235, 225), "TAP TO PLAY AGAIN");
    }
    pg_show();
}

/* The card at this point, or -1. */
static int card_at(int x, int y)
{
    int col = (x - LEFT) / (CARD_W + 6), row = (y - TOP) / (CARD_H + 6);
    return x >= LEFT && y >= TOP && col < COLS && row < ROWS ? row * COLS + col : -1;
}

int pod_main(void)
{
    deal();
    draw();
    for (;;) {
        pg_touch_t t = pg_frame(30);
        if (second >= 0 && (int32_t)(kg_time_ms() - hide_at) >= 0) {
            open[first] = open[second] = false;
            first = second = -1;
            draw();
        }
        if (!t.pressed) {
            continue;
        }
        if (pairs == CARDS / 2) {
            deal();
            draw();
            continue;
        }
        int i = card_at(t.x, t.y);
        if (second >= 0 || i < 0 || open[i] || found[i]) {
            continue;
        }
        open[i] = true;
        if (first < 0) {
            first = i;
        } else {
            moves++;
            if (face[first] == face[i]) {
                found[first] = found[i] = true;
                pairs++;
                first = -1;
            } else {
                second = i;
                hide_at = kg_time_ms() + 900U;
            }
        }
        draw();
    }
}
