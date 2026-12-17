/* Paint: drag to draw; pick a colour and brush on the left. */
#include "pg.h"

#define PANEL 96
#define COLORS 8
#define SIZES 3

static const uint16_t palette[COLORS] = {
    PG_RGB(30, 30, 40),   PG_RGB(230, 50, 70),  PG_RGB(250, 140, 30), PG_RGB(250, 210, 40),
    PG_RGB(40, 180, 90),  PG_RGB(40, 140, 230), PG_RGB(140, 80, 220), PG_RGB(250, 248, 242),
};
static const float sizes[SIZES] = {6.0f, 14.0f, 30.0f};
static int color = 5, size = 1;

static int swatch_x(int i) { return 26 + (i % 2) * 44; }
static int swatch_y(int i) { return 28 + (i / 2) * 44; }

static void panel(void)
{
    pg_round(0, 0, PANEL, PG_H, 0, PG_RGB(48, 52, 74), PG_RGB(28, 30, 46), 255);
    for (int i = 0; i < COLORS; i++) {
        if (i == color) {
            pg_circle((float)swatch_x(i), (float)swatch_y(i), 21.0f, PG_WHITE, 255);
        }
        pg_circle((float)swatch_x(i), (float)swatch_y(i), 17.0f, palette[i], 255);
    }
    for (int i = 0; i < SIZES; i++) {
        int y = 224 + i * 44;
        if (i == size) {
            pg_round(10, y - 20, 76, 40, 12, PG_RGB(100, 110, 160), PG_RGB(80, 88, 130), 255);
        }
        pg_circle(48.0f, (float)y, sizes[i] / 2.0f + 1.0f, PG_WHITE, 255);
    }
    pg_round(10, 372, 76, 46, 14, PG_RGB(240, 90, 100), PG_RGB(190, 40, 60), 255);
    pg_text_centred(48, 387, 16, PG_WHITE, "CLEAR");
    pg_show_rect(0, 0, PANEL, PG_H);
}

static void canvas(void)
{
    pg_rect(PANEL, 0, PG_W - PANEL, PG_H, palette[COLORS - 1]);
    pg_text_centred((PG_W + PANEL) / 2, 204, 26, PG_RGB(190, 188, 182), "DRAW HERE");
    pg_show_rect(PANEL, 0, PG_W - PANEL, PG_H);
}

int pod_main(void)
{
    bool drawing = false, empty = true;
    float lx = 0, ly = 0;

    panel();
    canvas();
    for (;;) {
        pg_touch_t t = pg_frame(12);
        if (t.pressed && t.x < PANEL) {
            for (int i = 0; i < COLORS; i++) {
                int ex = t.x - swatch_x(i), ey = t.y - swatch_y(i);
                if (ex * ex + ey * ey <= 22 * 22) {
                    color = i;
                }
            }
            if (t.y >= 204 && t.y < 336) {
                size = (t.y - 204) / 44;
            }
            if (t.y >= 372) {
                canvas();
                empty = true;
            }
            panel();
        }
        if (t.down && t.x >= PANEL) {
            float r = sizes[size] / 2.0f;
            float x = (float)t.x < PANEL + r ? PANEL + r : (float)t.x, y = (float)t.y;
            if (empty) {
                pg_rect(PANEL, 0, PG_W - PANEL, PG_H, palette[COLORS - 1]);
                pg_show_rect(PANEL, 0, PG_W - PANEL, PG_H);
                empty = false;
                drawing = false;
            }
            if (!drawing) {
                lx = x;
                ly = y;
            }
            pg_line(lx, ly, x, y, sizes[size], palette[color]);
            int left = (int)((lx < x ? lx : x) - r - 2), top = (int)((ly < y ? ly : y) - r - 2);
            int right = (int)((lx > x ? lx : x) + r + 2), bottom = (int)((ly > y ? ly : y) + r + 2);
            left = left < PANEL ? PANEL : left;
            pg_show_rect(left, top, right - left, bottom - top);
            lx = x;
            ly = y;
            drawing = true;
        } else {
            drawing = false;
        }
    }
}
