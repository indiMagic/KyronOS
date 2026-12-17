/* KGate API: the only way a Pod reaches the kernel. Versioned and append-only (GATE-05). */
#ifndef EMBRIN_KGATE_H
#define EMBRIN_KGATE_H

#include <stdint.h>

#define KG_API_MAJOR 0
#define KG_API_MINOR 4

/* Native ARM ABI: "svc #KG_SVC", call number in r12, arguments in r0-r3, result in r0. */
#define KG_SVC 0x4B

/* Call numbers. Never renumber or reuse one; add new calls at the end. */
#define KG_CALL_VERSION 0
#define KG_CALL_TIME_MS 1
#define KG_CALL_SLEEP_MS 2
#define KG_CALL_LOG 3
#define KG_CALL_EXIT 4
#define KG_CALL_SCREEN_SIZE 5 /* since 0.2 */
#define KG_CALL_FILL 6        /* since 0.2 */
#define KG_CALL_TEXT 7        /* since 0.2 */
#define KG_CALL_BLIT 8        /* since 0.3 */
#define KG_CALL_TOUCH 9       /* since 0.3 */
#define KG_CALL_SENSOR 10     /* since 0.4 */

/* Sensors for KG_CALL_SENSOR, each with the structure it fills. Append only. */
#define KG_SENSOR_SOUND 0    /* kg_sound_t */
#define KG_SENSOR_CHIP 1     /* kg_chip_t */
#define KG_SENSOR_CONTROLS 2 /* kg_controls_t */

#define KG_SOUND_SAMPLES 512

typedef struct {
    uint32_t rate;                     /* samples per second */
    int16_t samples[KG_SOUND_SAMPLES]; /* the most recent microphone samples */
} kg_sound_t;

typedef struct {
    int32_t temperature_mc; /* processor temperature in thousandths of a degree C */
    uint32_t supply_mv;     /* analog supply in millivolts */
    uint32_t battery_mv;    /* backup battery in millivolts */
} kg_chip_t;

#define KG_CONTROL_UP 0x01U
#define KG_CONTROL_DOWN 0x02U
#define KG_CONTROL_LEFT 0x04U
#define KG_CONTROL_RIGHT 0x08U
#define KG_CONTROL_SELECT 0x10U
#define KG_CONTROL_BUTTON 0x20U

typedef struct {
    uint32_t pressed; /* KG_CONTROL_ bits */
} kg_controls_t;

/* Argument of KG_CALL_BLIT: copy a w by h RGB565 rectangle to (x, y). */
typedef struct {
    int16_t x, y, w, h;
    uint16_t stride;   /* pixels from one source row to the next */
    uint16_t reserved; /* 0 */
    uint32_t pixels;   /* address of the first pixel, in the Pod's RAM or code */
} kg_blit_t;

/* Fields of the kg_touch() result. The press counter changes with every new touch. */
#define KG_TOUCH_DOWN(t) ((t) >> 31)
#define KG_TOUCH_PRESS(t) (((t) >> 24) & 0x7FU)
#define KG_TOUCH_X(t) ((int)(((t) >> 12) & 0xFFFU))
#define KG_TOUCH_Y(t) ((int)((t) & 0xFFFU))

/* Argument of the drawing calls. Coordinates are relative to the Pod's part of the screen. */
typedef struct {
    int16_t x, y, w, h;
    uint16_t color;    /* RGB565 */
    uint16_t text_len; /* KG_CALL_TEXT only */
    uint32_t text;     /* KG_CALL_TEXT only: address of the characters */
} kg_draw_t;

/* Returns the kernel's KGate version as (major << 16) | minor. */
uint32_t kg_version(void);
/* Returns milliseconds since boot. */
uint32_t kg_time_ms(void);
/* Suspends the Pod for at least ms milliseconds. */
void kg_sleep_ms(uint32_t ms);
/* Writes len bytes of text to the system log; returns 0, or a negative error. */
int32_t kg_log(const char *text, uint32_t len);
/* Ends the Pod and returns to Home. */
_Noreturn void kg_exit(int32_t code);
/* Returns the size of the Pod's drawing area as (width << 16) | height. */
uint32_t kg_screen_size(void);
/* Fills a rectangle with an RGB565 color; returns 0, or a negative error. */
int32_t kg_fill_rect(int x, int y, int w, int h, uint16_t color);
/* Draws len characters in an RGB565 color; returns 0, or a negative error. */
int32_t kg_draw_text(int x, int y, const char *text, uint32_t len, uint16_t color);
/* Copies a rectangle of pixels to the screen; returns 0, or a negative error. */
int32_t kg_blit(int x, int y, int w, int h, const uint16_t *pixels, int stride);
/* Returns the touch state in the Pod's area; see the KG_TOUCH_ macros. */
uint32_t kg_touch(void);
/* Reads a KG_SENSOR_ into its structure; returns 0, or a negative error. */
int32_t kg_sensor(uint32_t id, void *out);

#endif
