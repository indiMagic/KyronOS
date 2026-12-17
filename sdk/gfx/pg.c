#include "pg.h"

#include <math.h>
#include <string.h>

static uint16_t frame[PG_W * PG_H];

static float clamp01(float v)
{
    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

/* Blends color over one pixel; alpha 0-255. */
static inline void blend(int x, int y, uint16_t color, int alpha)
{
    if ((unsigned)x >= PG_W || (unsigned)y >= PG_H || alpha <= 0) {
        return;
    }
    uint16_t *p = &frame[y * PG_W + x];
    if (alpha >= 255) {
        *p = color;
        return;
    }
    uint32_t a = (uint32_t)alpha >> 3; /* 0-31 */
    uint32_t back = (*p | ((uint32_t)*p << 16)) & 0x07E0F81FU;
    uint32_t fore = (color | ((uint32_t)color << 16)) & 0x07E0F81FU;
    uint32_t mix = ((((fore - back) * a) >> 5) + back) & 0x07E0F81FU;
    *p = (uint16_t)(mix | (mix >> 16));
}

static uint16_t mix_colors(uint16_t a, uint16_t b, int t, int of)
{
    if (of <= 0) {
        return a;
    }
    int r = (a >> 11) + (((b >> 11) - (a >> 11)) * t) / of;
    int g = ((a >> 5) & 63) + ((((b >> 5) & 63) - ((a >> 5) & 63)) * t) / of;
    int bl = (a & 31) + (((b & 31) - (a & 31)) * t) / of;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

void pg_rect(int x, int y, int w, int h, uint16_t color)
{
    int x1 = x + w > PG_W ? PG_W : x + w;
    int y1 = y + h > PG_H ? PG_H : y + h;

    for (int row = y < 0 ? 0 : y; row < y1; row++) {
        for (int col = x < 0 ? 0 : x; col < x1; col++) {
            frame[row * PG_W + col] = color;
        }
    }
}

void pg_background(uint16_t top, uint16_t bottom)
{
    for (int y = 0; y < PG_H; y++) {
        uint16_t c = mix_colors(top, bottom, y, PG_H - 1);
        uint32_t pair = c | ((uint32_t)c << 16);
        uint32_t *row = (uint32_t *)(void *)&frame[y * PG_W];
        for (int x = 0; x < PG_W / 2; x++) {
            row[x] = pair;
        }
    }
}

void pg_round(int x, int y, int w, int h, int radius, uint16_t top, uint16_t bottom, int alpha)
{
    for (int row = 0; row < h; row++) {
        uint16_t color = mix_colors(top, bottom, row, h - 1);
        float dy = 0.0f;
        if (row < radius) {
            dy = (float)(radius - row) - 0.5f;
        } else if (row >= h - radius) {
            dy = (float)(row - (h - radius)) + 0.5f;
        }
        for (int col = 0; col < w; col++) {
            float dx = 0.0f;
            if (col < radius) {
                dx = (float)(radius - col) - 0.5f;
            } else if (col >= w - radius) {
                dx = (float)(col - (w - radius)) + 0.5f;
            }
            int a = alpha;
            if (dx > 0.0f && dy > 0.0f) {
                a = (int)(clamp01((float)radius + 0.5f - sqrtf(dx * dx + dy * dy)) * (float)alpha);
            }
            blend(x + col, y + row, color, a);
        }
    }
}

static void disc(float cx, float cy, float radius, uint16_t color, int alpha, bool glow)
{
    for (int y = (int)(cy - radius - 1); y <= (int)(cy + radius + 1); y++) {
        for (int x = (int)(cx - radius - 1); x <= (int)(cx + radius + 1); x++) {
            float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy;
            float d = sqrtf(dx * dx + dy * dy);
            float c;
            if (glow) {
                c = clamp01(1.0f - d / radius);
                c *= c;
            } else {
                c = clamp01(radius + 0.5f - d);
            }
            blend(x, y, color, (int)(c * (float)alpha));
        }
    }
}

void pg_circle(float cx, float cy, float radius, uint16_t color, int alpha)
{
    disc(cx, cy, radius, color, alpha, false);
}

void pg_glow(float cx, float cy, float radius, uint16_t color, int alpha)
{
    disc(cx, cy, radius, color, alpha, true);
}

void pg_line(float x0, float y0, float x1, float y1, float width, uint16_t color)
{
    float r = width / 2.0f, dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy;
    int left = (int)((x0 < x1 ? x0 : x1) - r - 1), right = (int)((x0 > x1 ? x0 : x1) + r + 1);
    int top = (int)((y0 < y1 ? y0 : y1) - r - 1), bottom = (int)((y0 > y1 ? y0 : y1) + r + 1);

    for (int y = top; y <= bottom; y++) {
        for (int x = left; x <= right; x++) {
            float px = (float)x + 0.5f - x0, py = (float)y + 0.5f - y0;
            float t = len2 > 0.0f ? clamp01((px * dx + py * dy) / len2) : 0.0f;
            float ex = px - t * dx, ey = py - t * dy;
            float c = clamp01(r + 0.5f - sqrtf(ex * ex + ey * ey));
            blend(x, y, color, (int)(c * 255.0f));
        }
    }
}

/* Stroke font on a grid 4 wide and 6 high. Each pair of digits is a point (x, y);
 * a space lifts the pen. Lower case is drawn as capitals. */
static const char *glyph(char c)
{
    static const char *const digits[] = {
        "103041453616050110 1531",
        "112026 0646",
        "01103041420646",
        "011030414233 1333 334445361605",
        "36300444",
        "400003334445361605",
        "30100105163645443303",
        "004016",
        "103041423313020110 130405163645443313",
        "43130201103041453616",
    };
    static const char *const capitals[] = {
        "0602204246 0444", "06003041423303 3344453606", "4130100105163645", "06003041453606",
        "40000646 0333", "400006 0333", "41301001051636454323", "0006 4046 0343", "1030 2026 1636",
        "4045361605", "0006 400346", "000646", "0600234046", "06004640", "103041453616050110",
        "06003041423303", "103041453616050110 2446", "06003041423303 2346", "413010010213334445361605",
        "0040 2026", "000516364540", "00022624 2642 4440 0004", "0016233640", "0046 4006", "002340 2326",
        "00400646",
    };

    if (c >= '0' && c <= '9') {
        return digits[c - '0'];
    }
    if (c >= 'a' && c <= 'z') {
        c = (char)(c - 'a' + 'A');
    }
    if (c == 'M') {
        return "0600234046";
    }
    if (c == 'W') {
        return "0016233640";
    }
    if (c == 'V') {
        return "002640";
    }
    if (c >= 'A' && c <= 'Z') {
        return capitals[c - 'A'];
    }
    switch (c) {
    case '+': return "2125 0343";
    case '-': return "0343";
    case '*': return "0145 4105";
    case '~': return "0343 2121 2525"; /* divide */
    case '/': return "0640";
    case '=': return "0242 0444";
    case '.': return "2626";
    case ',': return "2617";
    case ':': return "2222 2525";
    case '!': return "2024 2626";
    case '%': return "0640 0101 4545";
    case '<': return "104046160310 2234 3224"; /* backspace */
    case '>': return "004306";
    default: return "";
    }
}

static int advance(int size)
{
    return size * 5 / 6 + size / 12 + 1;
}

int pg_text_width(int size, const char *text)
{
    int n = (int)strlen(text);

    return n ? n * advance(size) - (advance(size) - size * 2 / 3) : 0;
}

void pg_text(int x, int y, int size, uint16_t color, const char *text)
{
    float unit = (float)size / 6.0f;
    float width = (float)size / 8.0f + 0.6f;

    for (; *text; text++, x += advance(size)) {
        const char *g = glyph(*text);
        float px = 0, py = 0;
        bool pen = false;
        while (g[0] && g[1]) {
            if (g[0] == ' ') {
                pen = false;
                g++;
                continue;
            }
            float nx = (float)x + (float)(g[0] - '0') * unit, ny = (float)y + (float)(g[1] - '0') * unit;
            g += 2;
            if (pen) {
                pg_line(px, py, nx, ny, width, color);
            } else if (*g == ' ' || *g == '\0') {
                pg_circle(nx, ny, width * 0.6f, color, 255);
            }
            px = nx;
            py = ny;
            pen = true;
        }
    }
}

void pg_text_centred(int cx, int y, int size, uint16_t color, const char *text)
{
    pg_text(cx - pg_text_width(size, text) / 2, y, size, color, text);
}

void pg_show(void)
{
    (void)kg_blit(0, 0, PG_W, PG_H, frame, PG_W);
}

void pg_show_rect(int x, int y, int w, int h)
{
    if (x < 0) {
        w += x;
        x = 0;
    }
    if (y < 0) {
        h += y;
        y = 0;
    }
    w = x + w > PG_W ? PG_W - x : w;
    h = y + h > PG_H ? PG_H - y : h;
    if (w > 0 && h > 0) {
        (void)kg_blit(x, y, w, h, &frame[y * PG_W + x], PG_W);
    }
}

pg_touch_t pg_frame(uint32_t period_ms)
{
    static uint32_t next, seen;
    static bool started;
    uint32_t now = kg_time_ms();

    next += period_ms;
    if ((int32_t)(next - now) < 1 || next - now > period_ms) {
        next = now + 1;
    }
    kg_sleep_ms(next - now);

    uint32_t t = kg_touch();
    pg_touch_t touch = {KG_TOUCH_DOWN(t) != 0, started && KG_TOUCH_PRESS(t) != seen,
                        KG_TOUCH_X(t), KG_TOUCH_Y(t)};
    seen = KG_TOUCH_PRESS(t);
    started = true;
    return touch;
}

uint32_t pg_random(uint32_t limit)
{
    static uint32_t state;

    if (state == 0) {
        state = kg_time_ms() | 1U;
    }
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return limit ? state % limit : 0;
}
