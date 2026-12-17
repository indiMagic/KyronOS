/* Calculator: four operations, percent, sign and backspace. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pg.h"

#define COLS 4
#define ROWS 5
#define KEY_W 188
#define KEY_H 56
#define KEY_X(c) (12 + (c) * 196)
#define KEY_Y(r) (118 + (r) * 62)

static const char *const keys[ROWS][COLS] = {
    {"C", "+-", "%", "~"},
    {"7", "8", "9", "*"},
    {"4", "5", "6", "-"},
    {"1", "2", "3", "+"},
    {"0", ".", "<", "="},
};

static char entry[24] = "0", history[64];
static double stored;
static char pending; /* operator waiting for its second number, or 0 */
static bool fresh = true, failed;

static void put(double value)
{
    if (!isfinite(value) || fabs(value) >= 1e12) {
        strcpy(entry, "ERROR");
        failed = true;
        return;
    }
    snprintf(entry, sizeof entry, "%.10g", value);
}

static double apply(double a, char op, double b)
{
    return op == '+' ? a + b : op == '-' ? a - b : op == '*' ? a * b : a / b;
}

static void press(const char *key)
{
    char c = key[0];
    size_t len = strlen(entry);

    if (failed && c != 'C') {
        return;
    }
    if (c == 'C') {
        strcpy(entry, "0");
        history[0] = '\0';
        pending = 0;
        fresh = true;
        failed = false;
    } else if ((c >= '0' && c <= '9') || c == '.') {
        if (fresh) {
            strcpy(entry, c == '.' ? "0." : key);
            fresh = false;
        } else if (c == '.' ? strchr(entry, '.') == NULL && len < 12 : len < 12) {
            if (strcmp(entry, "0") == 0 && c != '.') {
                entry[0] = c;
            } else {
                entry[len] = c;
                entry[len + 1] = '\0';
            }
        }
    } else if (c == '<') {
        if (!fresh && len > 1) {
            entry[len - 1] = '\0';
        } else {
            strcpy(entry, "0");
            fresh = true;
        }
    } else if (strcmp(key, "+-") == 0) {
        put(-atof(entry));
    } else if (c == '%') {
        put(atof(entry) / 100.0);
    } else if (c == '=') {
        if (pending) {
            double b = atof(entry);
            snprintf(history, sizeof history, "%.10g %c %.10g =", stored, pending, b);
            put(apply(stored, pending, b));
            pending = 0;
            fresh = true;
        }
    } else {
        if (pending && !fresh) {
            put(apply(stored, pending, atof(entry)));
        }
        stored = atof(entry);
        pending = c;
        fresh = true;
        snprintf(history, sizeof history, "%.10g %c", stored, pending);
    }
}

static void draw(int down_col, int down_row)
{
    pg_background(PG_RGB(18, 20, 38), PG_RGB(6, 8, 16));
    pg_round(12, 8, 776, 100, 18, PG_RGB(44, 52, 86), PG_RGB(28, 34, 60), 255);
    pg_text(776 - pg_text_width(18, history), 20, 18, PG_RGB(140, 160, 205), history);
    pg_text(772 - pg_text_width(46, entry), 50, 46, PG_WHITE, entry);

    for (int r = 0; r < ROWS; r++) {
        for (int c = 0; c < COLS; c++) {
            uint16_t top = PG_RGB(62, 70, 108), bottom = PG_RGB(40, 46, 76);
            if (c == 3) {
                top = PG_RGB(255, 170, 60);
                bottom = PG_RGB(226, 110, 30);
            } else if (r == 0) {
                top = PG_RGB(110, 122, 160);
                bottom = PG_RGB(80, 90, 126);
            }
            if (r == 4 && c == 3) {
                top = PG_RGB(60, 210, 140);
                bottom = PG_RGB(24, 150, 100);
            }
            bool down = c == down_col && r == down_row;
            int y = KEY_Y(r) + (down ? 2 : 0);
            if (!down) {
                pg_round(KEY_X(c), y + 3, KEY_W, KEY_H, 16, 0, 0, 110);
            }
            pg_round(KEY_X(c), y, KEY_W, KEY_H, 16, top, bottom, 255);
            if (down) {
                pg_round(KEY_X(c), y, KEY_W, KEY_H, 16, PG_WHITE, PG_WHITE, 80);
            }
            pg_text_centred(KEY_X(c) + KEY_W / 2, y + 16, 26, PG_WHITE, keys[r][c]);
        }
    }
    pg_show();
}

int pod_main(void)
{
    int col = -1, row = -1;

    draw(col, row);
    for (;;) {
        pg_touch_t t = pg_frame(25);
        if (t.pressed) {
            for (int r = 0; r < ROWS; r++) {
                for (int c = 0; c < COLS; c++) {
                    if (t.x >= KEY_X(c) && t.x < KEY_X(c) + KEY_W && t.y >= KEY_Y(r) &&
                        t.y < KEY_Y(r) + KEY_H) {
                        col = c;
                        row = r;
                        press(keys[r][c]);
                        draw(col, row);
                    }
                }
            }
        } else if (!t.down && col >= 0) {
            col = row = -1;
            draw(col, row);
        }
    }
}
