#include "kgate.h"

#include <stdio.h>
#include <string.h>

#include "graphics.h"
#include "home.h"
#include "embrin/kgate.h"
#include "embrin/port.h"
#include "os.h"
#include "pod_image.h"

#define LOG_MAX 100U
#define TEXT_MAX 64U
#define SLEEP_MAX_MS 60000U

/* The kernel's pointer for [ptr, ptr + len) if the Pod owns it, else NULL (GATE-04). */
static const uint8_t *pod_ptr(const kgate_pod_t *pod, uint32_t ptr, uint32_t len)
{
    if (kpod_range_ok(ptr, len, (uint32_t)(uintptr_t)pod->ram, pod->ram_size)) {
        return pod->ram + (ptr - (uint32_t)(uintptr_t)pod->ram);
    }
    if (kpod_range_ok(ptr, len, (uint32_t)(uintptr_t)pod->frame, pod->frame_size)) {
        return pod->frame + (ptr - (uint32_t)(uintptr_t)pod->frame);
    }
    if (kpod_range_ok(ptr, len, (uint32_t)(uintptr_t)pod->code, pod->code_size)) {
        return pod->code + (ptr - (uint32_t)(uintptr_t)pod->code);
    }
    return NULL;
}

static int32_t pod_log(const kgate_pod_t *pod, uint32_t ptr, uint32_t len)
{
    char line[160];
    const uint8_t *text = pod_ptr(pod, ptr, len);

    if (len > LOG_MAX || text == NULL) {
        return -1;
    }
    int n = snprintf(line, sizeof line - LOG_MAX, "[%s] ", pod->name);
    for (uint32_t i = 0; i < len; i++) {
        uint8_t c = text[i];
        line[n++] = (c >= 32 && c < 127) ? (char)c : '.';
    }
    line[n] = '\0';
    port_log(line);
    return 0;
}

static int32_t pod_draw(const kgate_pod_t *pod, uint32_t number, uint32_t ptr)
{
    kg_draw_t d;

    const uint8_t *arg = pod_ptr(pod, ptr, sizeof d);

    if (arg == NULL) {
        return -1;
    }
    memcpy(&d, arg, sizeof d);
    const gfx_rect_t area = home_pod_area();
    if (number == KG_CALL_FILL) {
        gfx_fill(area, (gfx_rect_t){area.x + d.x, area.y + d.y, d.w, d.h}, d.color);
        return 0;
    }
    const uint8_t *text = pod_ptr(pod, d.text, d.text_len);
    if (d.text_len > TEXT_MAX || text == NULL) {
        return -1;
    }
    gfx_text(area, area.x + d.x, area.y + d.y, (const char *)text, d.text_len, d.color, 1);
    return 0;
}

static int32_t pod_blit(const kgate_pod_t *pod, uint32_t ptr)
{
    const uint8_t *arg = pod_ptr(pod, ptr, sizeof(kg_blit_t));
    kg_blit_t b;

    if (arg == NULL) {
        return -1;
    }
    memcpy(&b, arg, sizeof b);
    if (b.w <= 0 || b.w > 1024 || b.h <= 0 || b.h > 1024 || b.stride < b.w || b.stride > 2048 ||
        (b.pixels & 1U) != 0) {
        return -1;
    }
    /* Bounded above, so this cannot overflow. */
    uint32_t bytes = ((uint32_t)(b.h - 1) * b.stride + (uint32_t)b.w) * 2U;
    const uint8_t *pixels = pod_ptr(pod, b.pixels, bytes);
    if (pixels == NULL) {
        return -1;
    }
    const gfx_rect_t area = home_pod_area();
    gfx_blit(area, area.x + b.x, area.y + b.y, b.w, b.h, b.stride,
             (const uint16_t *)(const void *)pixels);
    return 0;
}

/* The kernel writes a sensor's structure into the Pod's RAM, nowhere else (GATE-04). */
static int32_t pod_sensor(const kgate_pod_t *pod, uint32_t id, uint32_t ptr)
{
    static const uint32_t sizes[] = {
        [KG_SENSOR_SOUND] = sizeof(kg_sound_t),
        [KG_SENSOR_CHIP] = sizeof(kg_chip_t),
        [KG_SENSOR_CONTROLS] = sizeof(kg_controls_t),
    };

    if (id >= sizeof sizes / sizeof sizes[0] || (ptr & 3U) != 0 ||
        !kpod_range_ok(ptr, sizes[id], (uint32_t)(uintptr_t)pod->ram, pod->ram_size)) {
        return -1;
    }
    return port_sensor_read(id, (void *)(uintptr_t)ptr) ? 0 : -1;
}

/* Checks a Pod's buffers, then passes the operation to the driver (GATE-04). */
static int32_t pod_io(const kgate_pod_t *pod, uint32_t ptr)
{
    const uint8_t *arg = pod_ptr(pod, ptr, sizeof(kg_io_t));
    kg_io_t r;

    if (arg == NULL) {
        return -1;
    }
    memcpy(&r, arg, sizeof r);
    const uint8_t *tx = NULL;
    uint8_t *rx = NULL;
    if (r.tx != 0) {
        tx = r.tx_len <= KG_IO_MAX ? pod_ptr(pod, r.tx, r.tx_len) : NULL;
        if (tx == NULL) {
            return -1;
        }
    }
    if (r.rx != 0) {
        /* The kernel writes here, so it must be the Pod's own RAM, never its code. */
        if (r.rx_len > KG_IO_MAX ||
            !kpod_range_ok(r.rx, r.rx_len, (uint32_t)(uintptr_t)pod->ram, pod->ram_size)) {
            return -1;
        }
        rx = pod->ram + (r.rx - (uint32_t)(uintptr_t)pod->ram);
    }
    return port_io(r.op, r.channel, r.arg, tx, tx != NULL ? r.tx_len : 0U, rx, r.rx_len);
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
    case KG_CALL_BLIT:
        *result = (uint32_t)pod_blit(pod, a0);
        return KGATE_DONE;
    case KG_CALL_TOUCH:
        *result = *pod->touch;
        return KGATE_DONE;
    case KG_CALL_SENSOR:
        *result = (uint32_t)pod_sensor(pod, a0, a1);
        return KGATE_DONE;
    case KG_CALL_IO:
        *result = (uint32_t)pod_io(pod, a0);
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
