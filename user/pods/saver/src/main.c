/* Counts taps and how often it was opened, and keeps both in a file (STO-03). */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "embrin/kgate.h"
#include "pg.h"
#include "pod_memory.h"

typedef struct {
    uint32_t opened, taps;
} state_t;

int pod_main(void)
{
    state_t state = {0, 0};
    char line[128];

    if (kg_file_read("state", 0, &state, sizeof state) != (int32_t)sizeof state) {
        memset(&state, 0, sizeof state); /* the first time */
    }
    state.opened++;
    int32_t saved = kg_file_save("state", &state, sizeof state);
    snprintf(line, sizeof line, "opened %lu, taps %lu, save %ld", (unsigned long)state.opened,
             (unsigned long)state.taps, (long)saved);
    (void)kg_log(line, (uint32_t)strlen(line));

    uint32_t big_size = 0;
    uint8_t *big = kg_big_memory(&big_size);
    if (big != 0) {
        big[0] = 1; /* both ends must be writable */
        big[big_size - 1U] = 1;
    }

    for (;;) {
        pg_touch_t touch = pg_frame(30);
        if (touch.pressed) {
            state.taps++;
            saved = kg_file_save("state", &state, sizeof state);
        }
        pg_background(PG_BLACK, PG_BLACK);
        snprintf(line, sizeof line, "%lu", (unsigned long)state.taps);
        pg_text_centred(PG_W / 2, 90, 110, PG_WHITE, line);
        pg_text_centred(PG_W / 2, 230, 24, PG_GREY, "taps kept in flash. Tap anywhere.");
        snprintf(line, sizeof line, "Opened %lu times", (unsigned long)state.opened);
        pg_text_centred(PG_W / 2, 300, 24, PG_GREY, line);
        pod_memory_t m;
        pod_memory(&m);
        snprintf(line, sizeof line, "RAM %lu of %lu KB, stack free %lu, heap free %lu, big %lu MB",
                 (unsigned long)(m.ram_used / 1024U), (unsigned long)(m.ram_max / 1024U),
                 (unsigned long)m.stack_free, (unsigned long)m.heap_free,
                 (unsigned long)(big_size >> 20));
        pg_text_centred(PG_W / 2, 400, 18, PG_GREY, line);
        if (saved < 0) {
            pg_text_centred(PG_W / 2, 360, 24, PG_RED, "Not saved: no file system");
        }
        pg_show();
    }
}
