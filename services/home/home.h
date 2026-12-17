/* Kyron Home: one icon per stored Pod, and the bar shown above a running Pod. */
#ifndef KYRON_HOME_H
#define KYRON_HOME_H

#include <stdbool.h>

#include "graphics.h"
#include "kyron/pod.h"

#define HOME_MAX_ICONS 12
#define HOME_BAR_HEIGHT 48

/* Draws Home; names[i] is NULL for an empty place, icons[i] is that Pod's KPOD_ICON_SIDE
 * square RGB565 icon. message may be NULL. */
void home_draw(const char *const names[HOME_MAX_ICONS],
               const uint16_t *const icons[HOME_MAX_ICONS], const char *message);
/* Returns the icon at (x, y), or -1. */
int home_hit_icon(int x, int y);
/* Draws the bar over a running Pod and clears its area. */
void home_draw_pod_frame(const char *name);
/* True if (x, y) is the Home button of that bar. */
bool home_hit_button(int x, int y);
/* The part of the screen a Pod may draw on. */
gfx_rect_t home_pod_area(void);

#endif
