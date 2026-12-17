/* Pod graphics: anti-aliased drawing into a frame in the Pod's RAM, sent to the screen with
 * one system call. Lettering is a built-in vector stroke font. */
#ifndef KYRON_PG_H
#define KYRON_PG_H

#include <stdbool.h>
#include <stdint.h>

#include "kyron/kgate.h"

#define PG_W 800
#define PG_H 432
#define PG_RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
#define PG_WHITE 0xFFFFU

typedef struct {
    bool down;    /* finger on the screen */
    bool pressed; /* a new touch began since the last frame */
    int x, y;
} pg_touch_t;

void pg_rect(int x, int y, int w, int h, uint16_t color);
/* Vertical gradient over the whole frame. */
void pg_background(uint16_t top, uint16_t bottom);
/* Rounded rectangle with a vertical gradient; alpha 0-255. */
void pg_round(int x, int y, int w, int h, int radius, uint16_t top, uint16_t bottom, int alpha);
void pg_circle(float cx, float cy, float radius, uint16_t color, int alpha);
/* A circle that fades out from its centre. */
void pg_glow(float cx, float cy, float radius, uint16_t color, int alpha);
/* A line with round ends. */
void pg_line(float x0, float y0, float x1, float y1, float width, uint16_t color);
/* Text with its top left corner at (x, y); size is the letter height in pixels. */
void pg_text(int x, int y, int size, uint16_t color, const char *text);
int pg_text_width(int size, const char *text);
void pg_text_centred(int cx, int y, int size, uint16_t color, const char *text);

/* Sends the whole frame, or part of it, to the screen. */
void pg_show(void);
void pg_show_rect(int x, int y, int w, int h);
/* Sleeps until the next frame is due and returns the touch state. */
pg_touch_t pg_frame(uint32_t period_ms);
uint32_t pg_random(uint32_t limit);

#endif
