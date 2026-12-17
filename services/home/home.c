#include "home.h"

#include <string.h>

#define COLUMNS 4
#define ICON 112
#define BUTTON_W 120

#define BACKGROUND GFX_RGB(16, 24, 40)
#define BAR        GFX_RGB(32, 48, 80)
#define WHITE      GFX_RGB(255, 255, 255)
#define GREY       GFX_RGB(150, 160, 180)

static void centred(int cx, int y, const char *text, uint16_t color, int large)
{
    int len = (int)strlen(text);
    gfx_text(gfx_screen(), cx - gfx_text_width(len, large) / 2, y, text, len, color, large);
}

static gfx_rect_t cell(int index)
{
    int width, height;
    gfx_size(&width, &height);
    gfx_rect_t r;
    r.w = width / COLUMNS;
    r.h = (height - HOME_BAR_HEIGHT - 40) / 2;
    r.x = (index % COLUMNS) * r.w;
    r.y = HOME_BAR_HEIGHT + (index / COLUMNS) * r.h;
    return r;
}

static void bar(const char *title)
{
    gfx_rect_t screen = gfx_screen();
    gfx_fill(screen, (gfx_rect_t){0, 0, screen.w, HOME_BAR_HEIGHT}, BAR);
    gfx_text(screen, 16, 12, title, (int)strlen(title), WHITE, 1);
}

void home_draw(const char *const names[HOME_MAX_ICONS], const char *message)
{
    static const uint16_t colors[] = {
        GFX_RGB(64, 128, 220), GFX_RGB(70, 170, 100), GFX_RGB(210, 120, 50), GFX_RGB(150, 90, 200),
    };
    gfx_rect_t screen = gfx_screen();
    int shown = 0;

    gfx_fill(screen, screen, BACKGROUND);
    bar("KyronOS");
    for (int i = 0; i < HOME_MAX_ICONS; i++) {
        if (names[i] == NULL) {
            continue;
        }
        shown++;
        gfx_rect_t c = cell(i);
        gfx_rect_t icon = {c.x + (c.w - ICON) / 2, c.y + 24, ICON, ICON};
        gfx_fill(screen, icon, colors[i % 4]);
        char letter[2] = {names[i][0], '\0'};
        centred(c.x + c.w / 2, icon.y + ICON / 2 - 12, letter, WHITE, 1);
        centred(c.x + c.w / 2, icon.y + ICON + 8, names[i], WHITE, 0);
    }
    if (shown == 0) {
        centred(screen.w / 2, screen.h / 2, "No Pods stored", GREY, 1);
    }
    if (message != NULL) {
        centred(screen.w / 2, screen.h - 30, message, GREY, 0);
    }
}

int home_hit_icon(int x, int y)
{
    for (int i = 0; i < HOME_MAX_ICONS; i++) {
        gfx_rect_t c = cell(i);
        if (x >= c.x && x < c.x + c.w && y >= c.y && y < c.y + c.h) {
            return i;
        }
    }
    return -1;
}

void home_draw_pod_frame(const char *name)
{
    gfx_rect_t screen = gfx_screen();

    gfx_fill(screen, home_pod_area(), 0);
    bar(name);
    gfx_fill(screen, (gfx_rect_t){screen.w - BUTTON_W, 4, BUTTON_W - 8, HOME_BAR_HEIGHT - 8},
             GFX_RGB(190, 60, 60));
    centred(screen.w - BUTTON_W / 2 - 4, 12, "HOME", WHITE, 1);
}

bool home_hit_button(int x, int y)
{
    int width, height;
    gfx_size(&width, &height);
    return x >= width - BUTTON_W && y < HOME_BAR_HEIGHT;
}

gfx_rect_t home_pod_area(void)
{
    gfx_rect_t r = gfx_screen();
    r.y = HOME_BAR_HEIGHT;
    r.h -= HOME_BAR_HEIGHT;
    return r;
}
