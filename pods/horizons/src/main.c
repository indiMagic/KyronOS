/* Horizons: a gallery of twelve artworks. A scrolling grid, a full-screen viewer that pages
 * with the finger and closes with a pull down, favourites, and a slideshow. All pictures stay
 * in flash; each frame copies what it needs into the Pod's frame in SDRAM. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "art.h"
#include "pg.h"

#define HEADER_H 74
#define COLS 3
#define CELL_W 262
#define CELL_H 180
#define LEFT 14
#define FRAME_MS 16
#define SLIDE_MS 3200
#define FADE_MS 900
#define PINK PG_RGB(255, 55, 95)

typedef enum { GRID, VIEW, SHOW } screen_t;

static screen_t screen = GRID;
static uint16_t *px; /* the frame */
static bool favourite[ART_COUNT], only_favourites, dirty = true;

static int list[ART_COUNT], list_count; /* the artworks the grid shows */
static float scroll, speed;

static int current;       /* position in list[] */
static float offset;      /* sideways drag of the viewer, pixels */
static float pull;        /* downward drag */
static float chrome = 1;  /* 1: bars shown, 0: hidden */
static bool chrome_on = true;

static uint32_t slide_since;

/* finger */
static bool held;
static int start_x, start_y, last_x, last_y, axis; /* axis: 0 undecided, 1 across, 2 up/down */
static float flick;                                 /* recent movement per frame */

/* ---- pixels ---- */

/* Copies a picture to (x, y), showing only rows from clip_top down. */
static void paste(const uint16_t *from, int w, int h, int x, int y, int clip_top)
{
    const int x0 = x < 0 ? -x : 0, x1 = x + w > PG_W ? PG_W - x : w;

    if (x1 <= x0) {
        return;
    }
    for (int row = y < clip_top ? clip_top - y : 0; row < h && y + row < PG_H; row++) {
        memcpy(&px[(y + row) * PG_W + x + x0], &from[row * w + x0], (size_t)(x1 - x0) * 2U);
    }
}

/* A full picture stretched into a rectangle. */
static void stretch(const uint16_t *from, int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0) {
        return;
    }
    const uint32_t dx = (PG_W << 16) / (uint32_t)w, dy = (PG_H << 16) / (uint32_t)h;

    for (int row = y < 0 ? -y : 0; row < h && y + row < PG_H; row++) {
        const uint16_t *line = &from[(((uint32_t)row * dy) >> 16) * PG_W];
        uint16_t *to = &px[(y + row) * PG_W];
        for (int col = x < 0 ? -x : 0; col < w && x + col < PG_W; col++) {
            to[x + col] = line[((uint32_t)col * dx) >> 16];
        }
    }
}

/* a and b mixed, t from 0 (all a) to 32 (all b). */
static void crossfade(const uint16_t *a, const uint16_t *b, uint32_t t)
{
    for (int i = 0; i < PG_W * PG_H; i++) {
        const uint32_t p = (a[i] | ((uint32_t)a[i] << 16)) & 0x07E0F81FU;
        const uint32_t q = (b[i] | ((uint32_t)b[i] << 16)) & 0x07E0F81FU;
        const uint32_t m = ((((q - p) * t) >> 5) + p) & 0x07E0F81FU;
        px[i] = (uint16_t)(m | (m >> 16));
    }
}

/* Darkens rows, from "from" (strength 0-32) at y0 to "to" at y1. */
static void shade(int y0, int y1, int from, int to)
{
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < PG_H; y++) {
        const uint32_t keep = 32U - (uint32_t)(from + (to - from) * (y - y0) / (y1 - y0));
        uint16_t *p = &px[y * PG_W];
        for (int x = 0; x < PG_W; x++) {
            const uint32_t c = (p[x] | ((uint32_t)p[x] << 16)) & 0x07E0F81FU;
            const uint32_t m = ((c * keep) >> 5) & 0x07E0F81FU;
            p[x] = (uint16_t)(m | (m >> 16));
        }
    }
}

/* A heart of about 2 x size pixels, smooth at the edges. */
static void heart(int cx, int cy, int size, uint16_t color, int clip_top)
{
    for (int y = -size - 2; y <= size + 2; y++) {
        for (int x = -size - 3; x <= size + 3; x++) {
            int inside = 0;
            for (int s = 0; s < 4; s++) {
                const float u = ((float)x + (s & 1 ? 0.25F : -0.25F)) / (float)size * 1.18F;
                const float v = -((float)y + (s & 2 ? 0.25F : -0.25F)) / (float)size * 1.18F + 0.12F;
                const float k = u * u + v * v - 1.0F;
                inside += k * k * k - u * u * v * v * v <= 0.0F;
            }
            if (inside != 0 && cy + y >= clip_top) {
                pg_circle((float)(cx + x) + 0.5F, (float)(cy + y) + 0.5F, 0.75F, color, inside * 63);
            }
        }
    }
}

static void pill(int x, int y, int w, const char *label, bool on)
{
    pg_round(x, y, w, 34, 17, on ? PG_WHITE : PG_RAISED, on ? PG_WHITE : PG_RAISED, 255);
    pg_text_centred(x + w / 2, y + 9, 16, on ? PG_BLACK : PG_WHITE, label);
}

/* ---- the grid ---- */

static void build_list(void)
{
    list_count = 0;
    for (int i = 0; i < ART_COUNT; i++) {
        if (!only_favourites || favourite[i]) {
            list[list_count++] = i;
        }
    }
}

static float scroll_max(void)
{
    const int rows = (list_count + COLS - 1) / COLS;
    const float most = (float)(HEADER_H + rows * CELL_H - PG_H);
    return most > 0 ? most : 0;
}

static void tile_at(int i, int *x, int *y)
{
    *x = LEFT + (i % COLS) * CELL_W;
    *y = HEADER_H + 4 + (i / COLS) * CELL_H - (int)scroll;
}

static void draw_grid(int rise)
{
    pg_rect(0, 0, PG_W, PG_H, PG_BLACK);
    for (int i = 0; i < list_count; i++) {
        int x, y;
        tile_at(i, &x, &y);
        y += rise * (1 + i / COLS);
        if (y + CELL_H < HEADER_H || y >= PG_H) {
            continue;
        }
        const art_t *a = &art[list[i]];
        paste(a->thumb, THUMB_W, THUMB_H, x, y, HEADER_H);
        if (y + THUMB_H + 8 >= HEADER_H) {
            pg_text(x + 4, y + THUMB_H + 8, 17, PG_WHITE, a->title);
        }
        if (favourite[list[i]]) {
            heart(x + THUMB_W - 16, y + THUMB_H + 16, 8, PINK, HEADER_H);
        }
    }
    if (list_count == 0) {
        heart(PG_W / 2, 190, 34, PG_RAISED, 0);
        pg_text_centred(PG_W / 2, 250, 22, PG_WHITE, "No favourites yet");
        pg_text_centred(PG_W / 2, 286, 16, PG_GREY, "Open a picture and tap the heart");
    }
    pg_text(LEFT + 2, 18, 40, PG_WHITE, "Horizons");
    pill(392, 22, 82, "All", !only_favourites);
    pill(482, 22, 128, "Favourites", only_favourites);
    pg_round(642, 22, 144, 34, 17, PG_BLUE, PG_BLUE, 255);
    pg_text_centred(714, 31, 16, PG_WHITE, "Slideshow");
}

/* The picture grows out of its tile, or shrinks back into it. */
static void zoom(int i, bool opening)
{
    int tx, ty;
    tile_at(i, &tx, &ty);
    for (int step = 1; step <= 10; step++) {
        float t = (float)(opening ? step : 10 - step) / 10.0F;
        t = 1.0F - (1.0F - t) * (1.0F - t) * (1.0F - t);
        if (!opening) {
            draw_grid(0);
        }
        stretch(art[list[i]].full, (int)((float)tx * (1 - t)), (int)((float)ty * (1 - t)),
                (int)(THUMB_W + (PG_W - THUMB_W) * t), (int)(THUMB_H + (PG_H - THUMB_H) * t));
        pg_show();
        (void)pg_frame(FRAME_MS);
    }
}

/* ---- the viewer ---- */

static void draw_view(void)
{
    const art_t *a = &art[list[current]];

    if (pull > 0) {
        const float s = 1.0F - fminf(pull / 700.0F, 0.45F);
        const int w = (int)(PG_W * s), h = (int)(PG_H * s);
        pg_rect(0, 0, PG_W, PG_H, PG_BLACK);
        stretch(a->full, (PG_W - w) / 2 + (last_x - start_x) / 2, (PG_H - h) / 2 + (int)pull / 2, w, h);
        return;
    }
    const int dx = (int)offset;
    if (dx != 0) {
        pg_rect(0, 0, PG_W, PG_H, PG_BLACK);
        if (dx > 0 && current > 0) {
            paste(art[list[current - 1]].full, PG_W, PG_H, dx - PG_W - 18, 0, 0);
        } else if (dx < 0 && current + 1 < list_count) {
            paste(art[list[current + 1]].full, PG_W, PG_H, dx + PG_W + 18, 0, 0);
        }
    }
    paste(a->full, PG_W, PG_H, dx, 0, 0);

    if (chrome > 0.01F) {
        const int up = (int)((1 - chrome) * 90), down = (int)((1 - chrome) * 130);
        char where[24];
        shade(-up, 76 - up, (int)(22 * chrome), 0);
        shade(PG_H - 130 + down, PG_H + down, 0, (int)(27 * chrome));
        pg_line(30, 20 - up, 20, 30 - up, 3.5F, PG_WHITE);
        pg_line(20, 30 - up, 30, 40 - up, 3.5F, PG_WHITE);
        pg_text(40, 22 - up, 18, PG_WHITE, "Library");
        snprintf(where, sizeof where, "%d of %d", current + 1, list_count);
        pg_text_centred(PG_W / 2, 22 - up, 18, PG_WHITE, where);
        pg_text(26, PG_H - 70 + down, 30, PG_WHITE, a->title);
        pg_text(27, PG_H - 32 + down, 17, PG_RGB(215, 215, 220), a->text);
        pg_circle(742, (float)(PG_H - 44 + down), 26, PG_CARD, 215);
        heart(742, PG_H - 42 + down, 13, favourite[list[current]] ? PINK : PG_WHITE, 0);
        pg_round(560, PG_H - 62 + down, 144, 36, 18, PG_CARD, PG_CARD, 215);
        pg_text_centred(632, PG_H - 52 + down, 16, PG_WHITE, "Slideshow");
    }
}

static void slideshow(void)
{
    screen = SHOW;
    slide_since = 0;
}

static void draw_show(uint32_t now)
{
    if (slide_since == 0) {
        slide_since = now;
    }
    if (now - slide_since >= SLIDE_MS + FADE_MS) {
        current = (current + 1) % list_count;
        slide_since = now;
    }
    const uint32_t into = now - slide_since;
    const int next = (current + 1) % list_count;
    int shown = current;

    if (into <= SLIDE_MS) {
        paste(art[list[current]].full, PG_W, PG_H, 0, 0, 0);
    } else {
        const uint32_t t = (into - SLIDE_MS) * 32U / FADE_MS;
        crossfade(art[list[current]].full, art[list[next]].full, t > 32U ? 32U : t);
        shown = t > 16U ? next : current;
    }
    shade(PG_H - 90, PG_H, 0, 22);
    pg_text(26, PG_H - 46, 24, PG_WHITE, art[list[shown]].title);
    pg_rect(0, PG_H - 3, (int)(PG_W * into / (SLIDE_MS + FADE_MS)), 3, PG_WHITE);
}

/* ---- touch ---- */

static void tap(int x, int y)
{
    if (screen == SHOW) {
        screen = VIEW;
        offset = 0;
        chrome_on = true;
        return;
    }
    if (screen == GRID) {
        if (y < HEADER_H) {
            if (x >= 642) {
                if (list_count > 0) {
                    current = 0;
                    slideshow();
                }
            } else if (x >= 392 && x < 610) {
                only_favourites = x >= 478;
                scroll = speed = 0;
                build_list();
            }
            return;
        }
        for (int i = 0; i < list_count; i++) {
            int tx, ty;
            tile_at(i, &tx, &ty);
            if (x >= tx && x < tx + THUMB_W && y >= ty && y < ty + THUMB_H + 30) {
                current = i;
                offset = pull = 0;
                chrome = 0;
                chrome_on = true;
                zoom(i, true);
                screen = VIEW;
                return;
            }
        }
        return;
    }
    if (chrome_on && y < 66 && x < 160) { /* back */
        screen = GRID;
        build_list();
        if (current >= list_count) {
            current = 0;
        }
        if (list_count > 0) {
            zoom(current, false);
        }
    } else if (chrome_on && y > PG_H - 78 && x > 708) {
        favourite[list[current]] = !favourite[list[current]];
    } else if (chrome_on && y > PG_H - 74 && x >= 550 && x <= 708) {
        slideshow();
    } else {
        chrome_on = !chrome_on;
    }
}

static void press(int x, int y)
{
    held = true;
    start_x = last_x = x;
    start_y = last_y = y;
    axis = 0;
    flick = 0;
}

static void drag(int x, int y)
{
    const int mx = x - last_x, my = y - last_y;

    if (axis == 0) {
        if (abs(x - start_x) > 12 || abs(y - start_y) > 12) {
            axis = abs(x - start_x) > abs(y - start_y) ? 1 : 2;
        }
    }
    last_x = x;
    last_y = y;
    if (screen == GRID && axis == 2) {
        scroll -= (float)my * (scroll < 0 || scroll > scroll_max() ? 0.4F : 1.0F);
        flick = flick * 0.4F + (float)-my * 0.6F;
        dirty = true;
    } else if (screen == VIEW && axis == 1) {
        const bool edge = (current == 0 && x > start_x) ||
                          (current == list_count - 1 && x < start_x);
        offset = (float)(x - start_x) * (edge ? 0.35F : 1.0F);
        flick = flick * 0.4F + (float)mx * 0.6F;
        dirty = true;
    } else if (screen == VIEW && axis == 2) {
        pull = y > start_y ? (float)(y - start_y) : 0;
        dirty = true;
    }
}

static void release(void)
{
    held = false;
    dirty = true;
    if (axis == 0) {
        tap(start_x, start_y);
        return;
    }
    if (screen == GRID) {
        speed = flick;
    } else if (screen == VIEW && axis == 1) {
        /* Turn the page if it was pulled far enough or flicked; the offset keeps the picture
         * where it is and then glides home. */
        if ((offset < -200 || flick < -9) && current + 1 < list_count) {
            current++;
            offset += PG_W + 18;
        } else if ((offset > 200 || flick > 9) && current > 0) {
            current--;
            offset -= PG_W + 18;
        }
    } else if (screen == VIEW && axis == 2) {
        if (pull > 90) {
            pull = 0;
            screen = GRID;
            build_list();
            zoom(current < list_count ? current : 0, false);
        }
        pull = 0;
    }
}

/* Movement that goes on without the finger. */
static void settle(void)
{
    const float most = scroll_max();

    if (screen == GRID && !held) {
        if (fabsf(speed) > 0.4F) {
            scroll += speed;
            speed *= scroll < 0 || scroll > most ? 0.7F : 0.95F;
            dirty = true;
        }
        const float target = scroll < 0 ? 0 : scroll > most ? most : scroll;
        if (fabsf(target - scroll) > 0.5F) {
            scroll += (target - scroll) * 0.25F;
            dirty = true;
        } else {
            scroll = target;
        }
    }
    if (screen == VIEW) {
        if (!held && offset != 0) {
            offset *= 0.72F;
            if (fabsf(offset) < 1.5F) {
                offset = 0;
            }
            dirty = true;
        }
        const float want = chrome_on ? 1.0F : 0.0F;
        if (fabsf(chrome - want) > 0.01F) {
            chrome += (want - chrome) * 0.28F;
            dirty = true;
        } else if (chrome != want) {
            chrome = want;
            dirty = true;
        }
    }
}

int pod_main(void)
{
    px = pg_pixels();
    build_list();
    for (int step = 12; step >= 0; step--) { /* the rows rise into place */
        draw_grid(step * step / 2);
        pg_show();
        (void)pg_frame(FRAME_MS);
    }
    for (;;) {
        const pg_touch_t t = pg_frame(FRAME_MS);

        if (t.pressed) {
            press(t.x, t.y);
            speed = 0;
        }
        if (held) {
            if (t.down) {
                drag(t.x, t.y);
            } else {
                release();
            }
        }
        settle();
        if (screen == SHOW) {
            draw_show(kg_time_ms());
            pg_show();
        } else if (dirty) {
            dirty = false;
            if (screen == GRID) {
                draw_grid(0);
            } else {
                draw_view();
            }
            pg_show();
        }
    }
}
