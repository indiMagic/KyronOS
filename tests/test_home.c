/* Host test: Home turns pages on a swipe and reports taps.
 * gcc -std=c11 -Ikernel/include -Ikernel/services/graphics -Ikernel/services/home tests/test_home.c kernel/services/home/home.c
 *     kernel/services/graphics/graphics.c kernel/services/graphics/font/inter.c -o test && ./test */
#include <assert.h>
#include <stdio.h>

#include "home.h"
#include "embrin/port.h"

static uint16_t memory[800 * 480];

uint16_t *port_display_buffer(uint16_t *width, uint16_t *height)
{
    *width = 800;
    *height = 480;
    return memory;
}

void port_display_present_rows(uint16_t y, uint16_t rows) { (void)y; (void)rows; }

static uint32_t now;

static int touch(bool down, int x, int y)
{
    now += 20;
    return home_input(down, x, y, now);
}

static void settle(void)
{
    for (int i = 0; i < 40; i++) {
        (void)touch(false, 0, 0);
        (void)home_draw();
    }
}

static int tap(int x, int y)
{
    assert(touch(true, x, y) == -1);
    return touch(false, x, y);
}

static void swipe(int from, int to)
{
    for (int i = 0; i <= 8; i++) {
        assert(touch(true, from + (to - from) * i / 8, 200) == -1);
        (void)home_draw();
    }
    assert(touch(false, to, 200) == -1);
    settle();
}

int main(void)
{
    static uint16_t icon[KPOD_ICON_SIDE * KPOD_ICON_SIDE];
    static const char *names[11];
    static const uint16_t *icons[11];

    for (int i = 0; i < 11; i++) {
        names[i] = "Pod";
        icons[i] = icon;
    }
    home_set_pods(names, icons, 11);
    home_open(NULL);
    settle();

    assert(tap(100, 100) == 0);
    assert(tap(700, 270) == 7);
    assert(tap(400, 455) == -1);

    swipe(700, 200);
    assert(home_page() == 1);
    assert(tap(100, 100) == 8);
    assert(tap(100, 270) == -1); /* an empty slot */
    swipe(700, 100);             /* no page after the last one */
    assert(home_page() == 1);
    swipe(100, 700);
    assert(home_page() == 0);
    swipe(400, 420); /* too short to turn, and no tap */
    assert(home_page() == 0);

    /* A finger already down when Home opens does nothing. */
    home_open(NULL);
    assert(tap(100, 100) == -1);
    assert(tap(100, 100) == 0);
    /* Full screen: every row for the Pod and no Home button, but its corner is still
     * known; drawing the bar again brings both back. */
    home_draw_pod_frame("Movies");
    assert(home_pod_area().h < 480 && home_hit_button(790, 10));
    home_set_full(true, "Movies");
    assert(home_full() && home_pod_area().y == 0 && home_pod_area().h == 480);
    assert(!home_hit_button(790, 10) && home_hit_corner(790, 10));
    home_set_full(false, "Movies");
    assert(!home_full() && home_hit_button(790, 10));
    puts("home: all tests passed");
    return 0;
}
