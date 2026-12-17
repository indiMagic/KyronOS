/* Tic Tac Toe: you play crosses, the board plays noughts. */
#include <stdio.h>

#include "pg.h"

#define BOARD_X 56
#define BOARD_Y 18
#define CELL 132

enum { EMPTY, CROSS, NOUGHT };

static const uint8_t lines[8][3] = {{0, 1, 2}, {3, 4, 5}, {6, 7, 8}, {0, 3, 6},
                                    {1, 4, 7}, {2, 5, 8}, {0, 4, 8}, {2, 4, 6}};
static uint8_t cells[9];
static int wins, losses, draws;

/* The winning line, or -1. */
static int winner(void)
{
    for (int i = 0; i < 8; i++) {
        const uint8_t *l = lines[i];
        if (cells[l[0]] != EMPTY && cells[l[0]] == cells[l[1]] && cells[l[0]] == cells[l[2]]) {
            return i;
        }
    }
    return -1;
}

static bool full(void)
{
    for (int i = 0; i < 9; i++) {
        if (cells[i] == EMPTY) {
            return false;
        }
    }
    return true;
}

/* A free cell that completes a line for this side, or -1. */
static int completes(int side)
{
    for (int i = 0; i < 9; i++) {
        if (cells[i] == EMPTY) {
            cells[i] = (uint8_t)side;
            bool won = winner() >= 0;
            cells[i] = EMPTY;
            if (won) {
                return i;
            }
        }
    }
    return -1;
}

/* Wins or blocks when it can, otherwise prefers the centre; sometimes careless. */
static void board_move(void)
{
    int move = completes(NOUGHT);
    if (move < 0) {
        move = completes(CROSS);
    }
    if (move < 0 && cells[4] == EMPTY && pg_random(4) != 0) {
        move = 4;
    }
    while (move < 0) {
        int i = (int)pg_random(9);
        move = cells[i] == EMPTY ? i : -1;
    }
    cells[move] = NOUGHT;
}

static float centre_x(int i) { return (float)(BOARD_X + (i % 3) * CELL + CELL / 2); }
static float centre_y(int i) { return (float)(BOARD_Y + (i / 3) * CELL + CELL / 2); }

static void score_row(int y, const char *name, int value, uint16_t color)
{
    char text[16];
    pg_round(520, y, 232, 64, 16, PG_RGB(44, 36, 80), PG_RGB(28, 22, 56), 255);
    pg_text(540, y + 21, 22, color, name);
    snprintf(text, sizeof text, "%d", value);
    pg_text(732 - pg_text_width(32, text), y + 16, 32, PG_WHITE, text);
}

static void draw(bool your_turn, int line)
{
    pg_background(PG_RGB(34, 20, 58), PG_RGB(10, 6, 24));
    for (int i = 0; i < 9; i++) {
        int x = BOARD_X + (i % 3) * CELL, y = BOARD_Y + (i / 3) * CELL;
        pg_round(x + 5, y + 5, CELL - 10, CELL - 10, 20, PG_RGB(60, 48, 104), PG_RGB(38, 30, 72), 255);
        float cx = centre_x(i), cy = centre_y(i);
        if (cells[i] == CROSS) {
            pg_glow(cx, cy, 60.0f, PG_RGB(60, 220, 255), 70);
            pg_line(cx - 32, cy - 32, cx + 32, cy + 32, 16.0f, PG_RGB(90, 225, 255));
            pg_line(cx - 32, cy + 32, cx + 32, cy - 32, 16.0f, PG_RGB(90, 225, 255));
        } else if (cells[i] == NOUGHT) {
            pg_glow(cx, cy, 60.0f, PG_RGB(255, 110, 180), 70);
            pg_circle(cx, cy, 42.0f, PG_RGB(255, 125, 190), 255);
            pg_circle(cx, cy, 27.0f, PG_RGB(48, 38, 88), 255);
        }
    }
    if (line >= 0) {
        int a = lines[line][0], b = lines[line][2];
        pg_line(centre_x(a), centre_y(a), centre_x(b), centre_y(b), 12.0f, PG_RGB(255, 230, 110));
    }
    score_row(34, "YOU", wins, PG_RGB(90, 225, 255));
    score_row(110, "BOARD", losses, PG_RGB(255, 125, 190));
    score_row(186, "DRAWS", draws, PG_RGB(180, 180, 220));
    const char *status = line >= 0 ? (cells[lines[line][0]] == CROSS ? "YOU WIN!" : "BOARD WINS")
                         : full()  ? "A DRAW"
                         : your_turn ? "YOUR TURN"
                                     : "THINKING...";
    pg_text_centred(636, 294, 28, PG_WHITE, status);
    if (line >= 0 || full()) {
        pg_text_centred(636, 348, 18, PG_RGB(170, 160, 220), "TAP TO PLAY AGAIN");
    }
    pg_show();
}

int pod_main(void)
{
    bool your_turn = true, over = false;
    uint32_t move_at = 0;

    draw(true, -1);
    for (;;) {
        pg_touch_t t = pg_frame(30);
        bool changed = false;
        if (over) {
            if (t.pressed) {
                for (int i = 0; i < 9; i++) {
                    cells[i] = EMPTY;
                }
                over = false;
                your_turn = true;
                changed = true;
            }
        } else if (your_turn) {
            int col = (t.x - BOARD_X) / CELL, row = (t.y - BOARD_Y) / CELL;
            if (t.pressed && t.x >= BOARD_X && t.y >= BOARD_Y && col < 3 && row < 3 &&
                cells[row * 3 + col] == EMPTY) {
                cells[row * 3 + col] = CROSS;
                your_turn = false;
                move_at = kg_time_ms() + 450U;
                changed = true;
            }
        } else if ((int32_t)(kg_time_ms() - move_at) >= 0) {
            board_move();
            your_turn = true;
            changed = true;
        }
        if (changed) {
            int line = winner();
            if (!over && (line >= 0 || full())) {
                over = true;
                wins += line >= 0 && cells[lines[line][0]] == CROSS;
                losses += line >= 0 && cells[lines[line][0]] == NOUGHT;
                draws += line < 0;
            }
            draw(your_turn, line);
        }
    }
}
