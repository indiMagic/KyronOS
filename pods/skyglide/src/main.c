/* Skyglide: hold to climb, let go to glide down. Fly through four painted worlds, gather light,
 * dodge what drifts towards you. The joystick's button works as well as the screen.
 *
 * Every frame: the far panorama scrolls slowly, the near strip fast, sprites are blended on
 * top, and the frame is sent to the screen. All pictures are read straight from flash. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "art.h"
#include "pg.h"

#define CRAFT_X 150
#define MAX_HAZARDS 8
#define MAX_ORBS 14
#define MAX_SPARKS 48
#define LIVES 3
#define WORLD_LENGTH 9000.0F /* pixels flown per world */
#define FRONT_Y (PG_H - 150)

typedef enum { TITLE, PLAY, PAUSED, OVER } state_t;

typedef struct {
    bool live;
    float x, y, phase, amp;
} thing_t;

typedef struct {
    float x, y, dx, dy, life;
    uint16_t color;
} spark_t;

static state_t state = TITLE;
static uint16_t *px;

static float craft_y, craft_v, flown, speed, clock_s;
static int lives, score, gathered, best, world, lap;
static float hurt, shielded, banner, flash;
static thing_t hazards[MAX_HAZARDS], orbs[MAX_ORBS], power;
static spark_t sparks[MAX_SPARKS];
static float next_hazard, next_orbs, next_power;

/* ---- pixels ---- */

static void background(int which, float scroll)
{
    const int start = (int)scroll % BACK_W;
    const uint16_t *from = art_back[which];
    const int first = BACK_W - start < PG_W ? BACK_W - start : PG_W;

    for (int y = 0; y < PG_H; y++) {
        memcpy(&px[y * PG_W], &from[y * BACK_W + start], (size_t)first * 2U);
        if (first < PG_W) {
            memcpy(&px[y * PG_W + first], &from[y * BACK_W], (size_t)(PG_W - first) * 2U);
        }
    }
}

static inline uint16_t blend(uint16_t back, uint16_t fore, uint32_t a) /* a: 0-32 */
{
    const uint32_t b = (back | ((uint32_t)back << 16)) & 0x07E0F81FU;
    const uint32_t f = (fore | ((uint32_t)fore << 16)) & 0x07E0F81FU;
    const uint32_t m = ((((f - b) * a) >> 5) + b) & 0x07E0F81FU;
    return (uint16_t)(m | (m >> 16));
}

/* A run of pixels with coverage: clear ones skipped, solid ones copied. */
static void run(uint16_t *to, const uint16_t *color, const uint8_t *alpha, int count)
{
    typedef uint32_t __attribute__((aligned(1), may_alias)) any_word_t;

    for (int i = 0; i < count; i++) {
        if (i + 4 <= count) { /* four at once where they are all clear or all solid */
            const uint32_t four = *(const any_word_t *)(const void *)&alpha[i];
            if (four == 0U) {
                i += 3;
                continue;
            }
            if (four == 0xFFFFFFFFU) {
                *(any_word_t *)(void *)&to[i] = *(const any_word_t *)(const void *)&color[i];
                *(any_word_t *)(void *)&to[i + 2] = *(const any_word_t *)(const void *)&color[i + 2];
                i += 3;
                continue;
            }
        }
        const uint32_t a = alpha[i];
        if (a >= 248U) {
            to[i] = color[i];
        } else if (a > 7U) {
            to[i] = blend(to[i], color[i], a >> 3);
        }
    }
}

static void draw_sprite(const sprite_t *s, int x, int y)
{
    const int x0 = x < 0 ? -x : 0, x1 = x + s->width > PG_W ? PG_W - x : s->width;

    for (int row = y < 0 ? -y : 0; x1 > x0 && row < s->height && y + row < PG_H; row++) {
        const int at = row * s->width + x0;
        run(&px[(y + row) * PG_W + x + x0], &s->color[at], &s->alpha[at], x1 - x0);
    }
}

static void centred_sprite(const sprite_t *s, float x, float y)
{
    draw_sprite(s, (int)x - s->width / 2, (int)y - s->height / 2);
}

/* The part of one run that falls in picture columns [from, to), drawn at screen column x. */
static void span(uint16_t *line, const sprite_t *s, int row, int kind, int first, int end,
                 int from, int to, int x)
{
    const int a = first > from ? first : from, b = end < to ? end : to;

    if (b <= a) {
        return;
    }
    const int at = row * s->width + a;
    if (kind == 1) {
        memcpy(&line[x + a - from], &s->color[at], (size_t)(b - a) * 2U);
    } else {
        run(&line[x + a - from], &s->color[at], &s->alpha[at], b - a);
    }
}

static void foreground(int which, float scroll)
{
    const sprite_t *s = &art_front[which];
    const int start = (int)scroll % s->width;
    const int first = s->width - start < PG_W ? s->width - start : PG_W;

    for (int row = 0; row < s->height; row++) {
        uint16_t *line = &px[(FRONT_Y + row) * PG_W];
        int column = 0;
        for (uint32_t i = art_rows[which][row]; i < art_rows[which][row + 1]; i++) {
            const int kind = art_runs[which][i] >> 14, end = column + (art_runs[which][i] & 0x3FFF);
            if (kind != 0) {
                span(line, s, row, kind, column, end, start, start + first, 0);
                if (first < PG_W) {
                    span(line, s, row, kind, column, end, 0, PG_W - first, first);
                }
            }
            column = end;
        }
    }
}

static void dim(uint32_t keep) /* 0-32 */
{
    for (int i = 0; i < PG_W * PG_H; i++) {
        px[i] = blend(0, px[i], keep);
    }
}

/* ---- the game ---- */

static float uniform(float low, float high)
{
    return low + (high - low) * (float)pg_random(1000) / 1000.0F;
}

static void burst(float x, float y, uint16_t color, int count)
{
    for (int i = 0; i < MAX_SPARKS && count > 0; i++) {
        if (sparks[i].life <= 0) {
            const float angle = uniform(0, 6.283F), v = uniform(60, 260);
            sparks[i] = (spark_t){x, y, cosf(angle) * v, sinf(angle) * v, uniform(0.3F, 0.8F), color};
            count--;
        }
    }
}

static void new_game(void)
{
    craft_y = 180;
    craft_v = flown = clock_s = 0;
    speed = 210;
    lives = LIVES;
    score = gathered = world = lap = 0;
    hurt = shielded = flash = 0;
    banner = 2.5F;
    memset(hazards, 0, sizeof hazards);
    memset(orbs, 0, sizeof orbs);
    memset(sparks, 0, sizeof sparks);
    power.live = false;
    next_hazard = 1.6F;
    next_orbs = 0.8F;
    next_power = 12;
    state = PLAY;
}

static void spawn(float dt)
{
    next_hazard -= dt;
    next_orbs -= dt;
    next_power -= dt;
    if (next_hazard <= 0) {
        for (int i = 0; i < MAX_HAZARDS; i++) {
            if (!hazards[i].live) {
                hazards[i] = (thing_t){true, PG_W + 60, uniform(50, 340), uniform(0, 6),
                                       uniform(8, 20.0F + 14.0F * (float)(world + lap))};
                break;
            }
        }
        const float gap = 1.45F - 0.16F * (float)world - 0.2F * (float)lap;
        next_hazard = uniform(0.75F, 1.25F) * (gap < 0.55F ? 0.55F : gap);
    }
    if (next_orbs <= 0) { /* a wave of five */
        const float base = uniform(90, 300), swing = uniform(-55, 55);
        int made = 0;
        for (int i = 0; i < MAX_ORBS && made < 5; i++) {
            if (!orbs[i].live) {
                orbs[i] = (thing_t){true, PG_W + 40.0F + 52.0F * (float)made,
                                    base + swing * sinf((float)made * 0.8F), (float)made, 0};
                made++;
            }
        }
        next_orbs = uniform(1.8F, 3.0F);
    }
    if (next_power <= 0 && !power.live) {
        power = (thing_t){true, PG_W + 40, uniform(80, 320), 0, 40};
        next_power = uniform(14, 22);
    }
}

static bool near(float x, float y, float radius)
{
    const float dx = x - CRAFT_X, dy = (y - craft_y) * 1.35F; /* the craft is wide and flat */
    return dx * dx + dy * dy < radius * radius;
}

static void hit(void)
{
    if (hurt > 0) {
        return;
    }
    if (shielded > 0) {
        shielded = 0;
        hurt = 0.8F;
        burst(CRAFT_X, craft_y, PG_RGB(90, 200, 255), 24);
        return;
    }
    lives--;
    hurt = 1.8F;
    flash = 0.25F;
    burst(CRAFT_X, craft_y, PG_ORANGE, 30);
    if (lives <= 0) {
        state = OVER;
        clock_s = 0;
    }
}

static void update(float dt, bool lift)
{
    clock_s += dt;
    craft_v += (lift ? -900.0F : 620.0F) * dt;
    craft_v = craft_v < -310 ? -310 : craft_v > 330 ? 330 : craft_v;
    craft_y += craft_v * dt;
    if (craft_y < 24) {
        craft_y = 24;
        craft_v = 0;
    }
    if (craft_y > PG_H - 34) { /* clipped the ground: bounce */
        craft_y = PG_H - 34;
        craft_v = -300;
        hit();
    }

    speed += 4.0F * dt;
    flown += speed * dt;
    score += (int)(speed * dt / 6.0F);
    const int reached = (int)(flown / WORLD_LENGTH);
    if (reached % WORLDS != world || reached / WORLDS != lap) {
        world = reached % WORLDS;
        lap = reached / WORLDS;
        banner = 2.5F;
        flash = 0.4F;
        memset(hazards, 0, sizeof hazards);
    }
    spawn(dt);

    for (int i = 0; i < MAX_HAZARDS; i++) {
        thing_t *h = &hazards[i];
        if (h->live) {
            h->x -= (speed + 30.0F) * dt;
            h->phase += dt * 2.2F;
            const float y = h->y + h->amp * sinf(h->phase);
            const float reach = world == 1 ? 46.0F : 52.0F;
            if (near(h->x, y, reach)) {
                hit();
                burst(h->x, y, PG_GREY, 10);
                h->live = false;
            }
            h->live = h->live && h->x > -60;
        }
    }
    for (int i = 0; i < MAX_ORBS; i++) {
        thing_t *o = &orbs[i];
        if (o->live) {
            o->x -= speed * dt;
            o->phase += dt * 5.0F;
            if (near(o->x, o->y, 46)) {
                o->live = false;
                gathered++;
                score += 25;
                burst(o->x, o->y, PG_YELLOW, 6);
            }
            o->live = o->live && o->x > -30;
        }
    }
    if (power.live) {
        power.x -= speed * 0.8F * dt;
        power.phase += dt * 3.0F;
        if (near(power.x, power.y + power.amp * sinf(power.phase), 52)) {
            power.live = false;
            shielded = 8.0F;
            burst(power.x, power.y, PG_RGB(90, 200, 255), 16);
        }
        power.live = power.live && power.x > -40;
    }
    for (int i = 0; i < MAX_SPARKS; i++) {
        if (sparks[i].life > 0) {
            sparks[i].life -= dt;
            sparks[i].x += (sparks[i].dx - speed * 0.5F) * dt;
            sparks[i].y += sparks[i].dy * dt;
        }
    }
    hurt = hurt > dt ? hurt - dt : 0;
    shielded = shielded > dt ? shielded - dt : 0;
    banner = banner > dt ? banner - dt : 0;
    flash = flash > dt ? flash - dt : 0;
    if (state == OVER && score > best) {
        best = score;
    }
}

/* ---- drawing ---- */

static void panel(int x, int y, int w, int h)
{
    pg_round(x, y, w, h, h / 2 < 20 ? h / 2 : 20, PG_BLACK, PG_BLACK, 140);
}

static void button(int x, int y, int w, const char *label, uint16_t color)
{
    pg_round(x, y, w, 56, 28, color, color, 255);
    pg_text_centred(x + w / 2, y + 17, 22, PG_WHITE, label);
}

static void draw_world(void)
{
    background(world, flown * 0.3F);
    foreground(world, flown);
    for (int i = 0; i < MAX_ORBS; i++) {
        if (orbs[i].live) {
            centred_sprite(&art_orb, orbs[i].x, orbs[i].y + 4.0F * sinf(orbs[i].phase));
        }
    }
    for (int i = 0; i < MAX_HAZARDS; i++) {
        if (hazards[i].live) {
            centred_sprite(&art_hazard[world], hazards[i].x,
                           hazards[i].y + hazards[i].amp * sinf(hazards[i].phase));
        }
    }
    if (power.live) {
        centred_sprite(&art_shield, power.x, power.y + power.amp * sinf(power.phase));
    }
    /* The craft blinks while it recovers. */
    if (hurt <= 0 || ((int)(hurt * 12.0F) & 1) == 0) {
        int tilt = TILTS / 2 - (int)(craft_v / 75.0F);
        tilt = tilt < 0 ? 0 : tilt >= TILTS ? TILTS - 1 : tilt;
        centred_sprite(&art_craft[tilt], CRAFT_X, craft_y);
    }
    if (shielded > 0 && (shielded > 2.0F || ((int)(shielded * 8.0F) & 1) == 0)) {
        pg_glow(CRAFT_X, craft_y, 74, PG_RGB(90, 200, 255), 130);
    }
    for (int i = 0; i < MAX_SPARKS; i++) {
        if (sparks[i].life > 0) {
            pg_circle(sparks[i].x, sparks[i].y, 1.5F + 3.0F * sparks[i].life, sparks[i].color, 255);
        }
    }
}

static void draw_hud(void)
{
    static const char *const names[WORLDS] = {"Dawn Valley", "Neon Harbour", "Ember Canyon",
                                              "Deep Space"};
    char text[48];

    panel(12, 12, 170, 40);
    snprintf(text, sizeof text, "%d", score);
    pg_text(28, 21, 24, PG_WHITE, text);
    panel(310, 12, 180, 40);
    for (int i = 0; i < LIVES; i++) {
        pg_circle(370.0F + 30.0F * (float)i, 32, 9, i < lives ? PG_RED : PG_RAISED, 255);
    }
    panel(742, 12, 46, 40); /* pause */
    pg_rect(756, 22, 6, 20, PG_WHITE);
    pg_rect(768, 22, 6, 20, PG_WHITE);
    /* how far through this world */
    pg_rect(310, 58, 180, 4, PG_RAISED);
    pg_rect(310, 58, (int)(180.0F * fmodf(flown, WORLD_LENGTH) / WORLD_LENGTH), 4, PG_WHITE);

    if (banner > 0) {
        panel(250, 150, 300, 92);
        snprintf(text, sizeof text, lap ? "World %d, round %d" : "World %d", world + 1, lap + 1);
        pg_text_centred(400, 164, 18, PG_RGB(215, 215, 225), text);
        pg_text_centred(400, 194, 32, PG_WHITE, names[world]);
    }
}

static void draw_title(float t)
{
    memcpy(px, art_title_picture, PG_W * PG_H * 2);
    pg_text(42, 40, 72, PG_WHITE, "Skyglide");
    pg_text(46, 140, 20, PG_WHITE, "Hold to climb. Let go to glide.");
    button(46, 182, 220, "Play", PG_BLUE);
    if (best > 0) {
        char text[32];
        snprintf(text, sizeof text, "Best %d", best);
        pg_text(46, 258, 20, PG_WHITE, text);
    }
    pg_circle(742, 390, 4.0F + 2.0F * sinf(t * 3.0F), PG_WHITE, 180);
}

static void card(const char *title, const char *first, const char *second)
{
    pg_round(200, 70, 400, 292, 28, PG_CARD, PG_CARD, 235);
    pg_text_centred(400, 96, 38, PG_WHITE, title);
    pg_text_centred(400, 152, 22, PG_WHITE, first);
    pg_text_centred(400, 184, 18, PG_GREY, second);
    button(250, 218, 300, state == PAUSED ? "Resume" : "Fly again", PG_BLUE);
    button(250, 286, 300, "Title screen", PG_RAISED);
}

int pod_main(void)
{
    px = pg_pixels();
    uint32_t before = kg_time_ms();
    float title_time = 0;
    bool was_down = false;

    for (;;) {
        const pg_touch_t t = pg_frame(33);
        const uint32_t now = kg_time_ms();
        float dt = (float)(now - before) / 1000.0F;
        before = now;
        dt = dt > 0.05F ? 0.05F : dt; /* never jump through things */

        kg_controls_t pad = {0};
        const bool button_down = kg_sensor(KG_SENSOR_CONTROLS, &pad) == 0 &&
                                 (pad.pressed & (KG_CONTROL_SELECT | KG_CONTROL_BUTTON | KG_CONTROL_UP)) != 0;
        const bool down = t.down || button_down;
        const bool tapped = t.pressed || (button_down && !was_down);
        was_down = down;

        switch (state) {
        case TITLE:
            title_time += dt;
            draw_title(title_time);
            if (tapped) {
                new_game();
            }
            break;
        case PLAY:
            if (t.pressed && t.x > 730 && t.y < 64) {
                state = PAUSED;
                draw_world();
                dim(14);
                card("Paused", "Take a breath.", "");
                break;
            }
            update(dt, down);
            draw_world();
            if (flash > 0) {
                pg_round(0, 0, PG_W, PG_H, 0, PG_WHITE, PG_WHITE, (int)(flash * 400.0F));
            }
            draw_hud();
            if (state == OVER) {
                char line[40], more[48];
                dim(14);
                snprintf(line, sizeof line, "Score %d", score);
                snprintf(more, sizeof more, "%d lights gathered.  Best %d", gathered, best);
                card("Down you go", line, more);
            }
            break;
        case PAUSED:
        case OVER:
            clock_s += dt;
            /* A short wait, so a finger still flying does not press a button. */
            if (tapped && (state == PAUSED || clock_s > 0.8F) && t.x >= 250 && t.x <= 550) {
                if (t.y >= 218 && t.y < 274) {
                    if (state == PAUSED) {
                        state = PLAY;
                    } else {
                        new_game();
                    }
                } else if (t.y >= 286 && t.y < 342) {
                    state = TITLE;
                }
            }
            continue; /* the card is already on the screen */
        }
        pg_show();
        if (state == PAUSED) {
            clock_s = 0;
        }
    }
}
