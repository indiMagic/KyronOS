/* Example Pod: shows a greeting and a countdown, then returns to Home. */
#include <string.h>

#include "kyron/kgate.h"

#define WHITE 0xFFFFU
#define GREEN 0x47E8U

static void say(const char *text)
{
    (void)kg_log(text, (uint32_t)strlen(text));
}

static void show(int x, int y, const char *text, uint16_t color)
{
    (void)kg_draw_text(x, y, text, (uint32_t)strlen(text), color);
}

int pod_main(void)
{
    say("Hello from a Pod");
    show(40, 40, "Hello from a Pod", WHITE);
    show(40, 80, "I run in a sandbox in SDRAM", WHITE);

    for (int left = 9; left >= 0; left--) {
        char text[] = "Back to Home in 0 s";
        text[16] = (char)('0' + left);
        (void)kg_fill_rect(40, 160, 400, 32, 0);
        show(40, 160, text, GREEN);
        kg_sleep_ms(1000);
    }
    return 0;
}
