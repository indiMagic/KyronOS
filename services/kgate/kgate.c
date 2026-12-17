#include "kgate.h"

#include <stdio.h>
#include <string.h>

#include "graphics.h"
#include "home.h"
#include "kyron/kgate.h"
#include "kyron/port.h"
#include "os.h"
#include "pod_image.h"

#define LOG_MAX 100U
#define TEXT_MAX 64U
#define SLEEP_MAX_MS 60000U

static int32_t pod_log(const kgate_pod_t *pod, uint32_t ptr, uint32_t len)
{
    char line[160];

    if (len > LOG_MAX || !kpod_range_ok(ptr, len, pod->addr, pod->size)) {
        return -1;
    }
    int n = snprintf(line, sizeof line - LOG_MAX, "[%s] ", pod->name);
    for (uint32_t i = 0; i < len; i++) {
        uint8_t c = pod->base[ptr - pod->addr + i];
        line[n++] = (c >= 32 && c < 127) ? (char)c : '.';
    }
    line[n] = '\0';
    port_log(line);
    return 0;
}

static int32_t pod_draw(const kgate_pod_t *pod, uint32_t number, uint32_t ptr)
{
    kg_draw_t d;

    if (!kpod_range_ok(ptr, sizeof d, pod->addr, pod->size)) {
        return -1;
    }
    memcpy(&d, pod->base + (ptr - pod->addr), sizeof d);
    const gfx_rect_t area = home_pod_area();
    if (number == KG_CALL_FILL) {
        gfx_fill(area, (gfx_rect_t){area.x + d.x, area.y + d.y, d.w, d.h}, d.color);
        return 0;
    }
    if (d.text_len > TEXT_MAX || !kpod_range_ok(d.text, d.text_len, pod->addr, pod->size)) {
        return -1;
    }
    gfx_text(area, area.x + d.x, area.y + d.y, (const char *)pod->base + (d.text - pod->addr),
             d.text_len, d.color, 1);
    return 0;
}

kgate_action_t kgate_call(const kgate_pod_t *pod, uint32_t number, uint32_t a0, uint32_t a1,
                          uint32_t *result, uint32_t *sleep_ms)
{
    char line[96];

    *result = 0;
    switch (number) {
    case KG_CALL_VERSION:
        *result = ((uint32_t)KG_API_MAJOR << 16) | KG_API_MINOR;
        return KGATE_DONE;
    case KG_CALL_TIME_MS:
        *result = os_time_ms();
        return KGATE_DONE;
    case KG_CALL_SLEEP_MS:
        *sleep_ms = a0 > SLEEP_MAX_MS ? SLEEP_MAX_MS : a0;
        return KGATE_SLEEP;
    case KG_CALL_LOG:
        *result = (uint32_t)pod_log(pod, a0, a1);
        return KGATE_DONE;
    case KG_CALL_SCREEN_SIZE: {
        gfx_rect_t area = home_pod_area();
        *result = ((uint32_t)area.w << 16) | (uint32_t)area.h;
        return KGATE_DONE;
    }
    case KG_CALL_FILL:
    case KG_CALL_TEXT:
        *result = (uint32_t)pod_draw(pod, number, a0);
        return KGATE_DONE;
    case KG_CALL_EXIT:
        snprintf(line, sizeof line, "Pod '%s' exited with code %ld", pod->name, (long)(int32_t)a0);
        port_log(line);
        return KGATE_END;
    default:
        snprintf(line, sizeof line, "Pod '%s' stopped: unknown call %lu", pod->name,
                 (unsigned long)number);
        port_log(line);
        return KGATE_END;
    }
}
