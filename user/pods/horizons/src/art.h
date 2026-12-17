/* The artworks, painted by make_art.py and kept in the Pod's flash as RGB565 pixels. */
#ifndef HORIZONS_ART_H
#define HORIZONS_ART_H

#include <stdint.h>

#define ART_COUNT 12
#define THUMB_W 248
#define THUMB_H 140

typedef struct {
    const char *title, *text;
    const uint16_t *full;  /* 800 x 432 */
    const uint16_t *thumb; /* THUMB_W x THUMB_H, rounded corners on black */
} art_t;

extern const art_t art[ART_COUNT];

#endif
