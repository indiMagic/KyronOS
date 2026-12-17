/* Skyglide's pictures, painted by make_art.py and kept in the Pod's flash. */
#ifndef SKYGLIDE_ART_H
#define SKYGLIDE_ART_H

#include <stdint.h>

#define WORLDS 4
#define TILTS 9          /* craft pictures, 6 degrees apart, the middle one level */
#define BACK_W 2000      /* far panorama, 432 high, repeats sideways */

typedef struct {
    uint16_t width, height;
    const uint16_t *color; /* RGB565 */
    const uint8_t *alpha;  /* coverage, 0-255 */
} sprite_t;

extern const uint16_t *const art_back[WORLDS];
/* The near strips again as runs: kind (0 blank, 1 solid, 2 soft) in the top two bits, length
 * below. Row r of strip w is art_runs[w] from art_rows[w][r] up to art_rows[w][r + 1]. */
extern const uint16_t *const art_runs[WORLDS];
extern const uint32_t *const art_rows[WORLDS];
extern const uint16_t *const art_title_picture; /* 800 x 432 */
extern const sprite_t art_front[WORLDS], art_craft[TILTS], art_hazard[WORLDS], art_orb, art_shield;

#endif
