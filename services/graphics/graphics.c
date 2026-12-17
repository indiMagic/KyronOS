#include "graphics.h"

#include <stdbool.h>
#include <stdint.h>

#include "font/fonts.h"
#include "kyron/port.h"

static bool dirty;

void gfx_size(int *width, int *height)
{
    uint16_t w, h;
    (void)port_display_buffer(&w, &h);
    *width = w;
    *height = h;
}

gfx_rect_t gfx_screen(void)
{
    gfx_rect_t r = {0, 0, 0, 0};
    gfx_size(&r.w, &r.h);
    return r;
}

static int max_of(int a, int b) { return a > b ? a : b; }
static int min_of(int a, int b) { return a < b ? a : b; }

void gfx_fill(gfx_rect_t clip, gfx_rect_t rect, uint16_t color)
{
    uint16_t width, height;
    uint16_t *buffer = port_display_buffer(&width, &height);
    int x0 = max_of(max_of(rect.x, clip.x), 0);
    int y0 = max_of(max_of(rect.y, clip.y), 0);
    int x1 = min_of(min_of(rect.x + rect.w, clip.x + clip.w), width);
    int y1 = min_of(min_of(rect.y + rect.h, clip.y + clip.h), height);

    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            buffer[y * width + x] = color;
        }
    }
    dirty = true;
}

void gfx_image(int x, int y, int w, int h, const uint16_t *pixels)
{
    const gfx_rect_t screen = gfx_screen();

    for (int row = 0; row < h; row++) {
        for (int col = 0; col < w; col++) {
            gfx_fill(screen, (gfx_rect_t){x + col, y + row, 1, 1}, pixels[row * w + col]);
        }
    }
}

/* Word copies: the C library's small memcpy moves one byte at a time. */
static void copy_row(uint16_t *to, const uint16_t *from, int count)
{
    if (count > 0 && ((uintptr_t)to & 2U) != 0) {
        *to++ = *from++;
        count--;
    }
    if (((uintptr_t)from & 2U) == 0) {
        for (; count >= 2; count -= 2, to += 2, from += 2) {
            *(uint32_t *)(void *)to = *(const uint32_t *)(const void *)from;
        }
    }
    while (count-- > 0) {
        *to++ = *from++;
    }
}

void gfx_blit(gfx_rect_t clip, int x, int y, int w, int h, int stride, const uint16_t *pixels)
{
    uint16_t width, height;
    uint16_t *buffer = port_display_buffer(&width, &height);
    int x0 = max_of(max_of(x, clip.x), 0);
    int y0 = max_of(max_of(y, clip.y), 0);
    int x1 = min_of(min_of(x + w, clip.x + clip.w), width);
    int y1 = min_of(min_of(y + h, clip.y + clip.h), height);

    for (int row = y0; row < y1; row++) {
        copy_row(buffer + row * width + x0, pixels + (row - y) * stride + (x0 - x), x1 - x0);
    }
    dirty = true;
}

int gfx_text_width(int len, int large)
{
    return len * (large ? Font24.Width : Font16.Width);
}

void gfx_text(gfx_rect_t clip, int x, int y, const char *text, int len, uint16_t color, int large)
{
    const sFONT *font = large ? &Font24 : &Font16;
    const int row_bytes = (font->Width + 7) / 8;

    for (int i = 0; i < len; i++, x += font->Width) {
        int c = (uint8_t)text[i];
        if (c < 32 || c > 126) {
            c = '.';
        }
        const uint8_t *glyph = &font->table[(c - 32) * font->Height * row_bytes];
        for (int row = 0; row < font->Height; row++) {
            for (int col = 0; col < font->Width; col++) {
                if (glyph[row * row_bytes + col / 8] & (0x80 >> (col % 8))) {
                    gfx_fill(clip, (gfx_rect_t){x + col, y + row, 1, 1}, color);
                }
            }
        }
    }
}

void gfx_present(void)
{
    if (dirty) {
        port_display_present();
        dirty = false;
    }
}
