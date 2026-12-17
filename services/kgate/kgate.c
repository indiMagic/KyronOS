#include "kgate.h"

#include <stdio.h>

#include "kyron/kgate.h"
#include "kyron/port.h"
#include "os.h"
#include "pod_image.h"

#define LOG_MAX 100U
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

bool kgate_call(const kgate_pod_t *pod, uint32_t number, uint32_t a0, uint32_t a1, uint32_t *result)
{
    char line[96];

    *result = 0;
    switch (number) {
    case KG_CALL_VERSION:
        *result = ((uint32_t)KG_API_MAJOR << 16) | KG_API_MINOR;
        return true;
    case KG_CALL_TIME_MS:
        *result = os_time_ms();
        return true;
    case KG_CALL_SLEEP_MS:
        os_sleep_ms(a0 > SLEEP_MAX_MS ? SLEEP_MAX_MS : a0);
        return true;
    case KG_CALL_LOG:
        *result = (uint32_t)pod_log(pod, a0, a1);
        return true;
    case KG_CALL_EXIT:
        snprintf(line, sizeof line, "Pod '%s' exited with code %ld", pod->name, (long)(int32_t)a0);
        port_log(line);
        return false;
    default:
        snprintf(line, sizeof line, "Pod '%s' stopped: unknown call %lu", pod->name,
                 (unsigned long)number);
        port_log(line);
        return false;
    }
}
