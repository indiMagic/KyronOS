/* Host test: drawing stays inside the clip rectangle and the screen.
 * gcc -std=c11 -Ikernel/include -Ikernel/services/graphics tests/test_graphics.c kernel/services/graphics/graphics.c
 *     kernel/services/graphics/font/inter.c -o test && ./test */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "graphics.h"
#include "embrin/port.h"

#define W 64
#define H 48

static uint16_t memory[W * (H + 2)]; /* a guard row above and below the screen */
static int presents;

uint16_t *port_display_buffer(uint16_t *width, uint16_t *height)
{
    *width = W;
    *height = H;
    return memory + W;
}

void port_display_present_rows(uint16_t y, uint16_t rows)
{
    assert(y + rows <= H);
    presents++;
}

static int count(void)
{
    int n = 0;
    for (int i = 0; i < W * (H + 2); i++) {
        n += memory[i] != 0;
    }
    return n;
}

int main(void)
{
    gfx_present();
    assert(presents == 0);

    gfx_fill(gfx_screen(), (gfx_rect_t){-100, -100, 1000, 1000}, 1);
    assert(count() == W * H);
    gfx_present();
    gfx_present();
    assert(presents == 1);

    memset(memory, 0, sizeof memory);
    gfx_fill((gfx_rect_t){10, 10, 5, 5}, gfx_screen(), 1);
    assert(count() == 25);

    memset(memory, 0, sizeof memory);
    gfx_text((gfx_rect_t){0, 0, 8, 8}, -3, -3, "WWWW", 4, 1, 1);
    assert(count() > 0 && count() <= 64);
    for (int i = 0; i < W; i++) {
        assert(memory[i] == 0 && memory[W * (H + 1) + i] == 0);
    }
    puts("graphics: all tests passed");
    return 0;
}
