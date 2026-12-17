/* KGate API: the only way a Pod reaches the kernel. Versioned and append-only (GATE-05). */
#ifndef KYRON_KGATE_H
#define KYRON_KGATE_H

#include <stdint.h>

#define KG_API_MAJOR 0
#define KG_API_MINOR 2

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

#endif
