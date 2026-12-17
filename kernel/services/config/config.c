#include "config.h"

#include <stdio.h>
#include <string.h>

static uint32_t crc32(const uint8_t *data, uint32_t len)
{
    uint32_t crc = 0xFFFFFFFFU;

    while (len--) {
        crc ^= *data++;
        for (int i = 0; i < 8; i++) {
            crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1U)));
        }
    }
    return ~crc;
}

const char *config_newest(const uint8_t *const copy[2], const uint32_t size[2], uint32_t *length)
{
    const char *best = NULL;
    uint32_t sequence = 0;

    for (int i = 0; i < 2; i++) {
        config_header_t h;
        if (copy[i] == NULL || size[i] < sizeof h) {
            continue;
        }
        memcpy(&h, copy[i], sizeof h);
        if (h.magic != CONFIG_MAGIC || h.length > CONFIG_TEXT_MAX || h.length > size[i] - sizeof h ||
            crc32(copy[i] + sizeof h, h.length) != h.crc32) {
            continue;
        }
        if (best == NULL || h.sequence > sequence) {
            best = (const char *)copy[i] + sizeof h;
            sequence = h.sequence;
            *length = h.length;
        }
    }
    return best;
}

/* The next word of a line without its spaces; a '#' ends the line. */
static void trim(const char **from, const char **to)
{
    while (*from < *to && (**from == ' ' || **from == '\t')) {
        (*from)++;
    }
    while (*to > *from && ((*to)[-1] == ' ' || (*to)[-1] == '\t' || (*to)[-1] == '\r')) {
        (*to)--;
    }
}

static void copy_word(char *out, size_t room, const char *from, const char *to)
{
    trim(&from, &to);
    const size_t n = (size_t)(to - from) < room - 1U ? (size_t)(to - from) : room - 1U;
    memcpy(out, from, n);
    out[n] = '\0';
}

static int driver_index(const char *name)
{
    const port_driver_t *d;

    for (uint32_t i = 0; i < CONFIG_DRIVERS && (d = port_driver(i)) != NULL; i++) {
        if (strcmp(d->name, name) == 0) {
            return (int)i;
        }
    }
    return -1;
}

static bool number(const char *text, uint32_t *value)
{
    uint32_t n = 0;

    if (*text == '\0') {
        return false;
    }
    for (; *text != '\0'; text++) {
        if (*text < '0' || *text > '9' || n > 100000000U) {
            return false;
        }
        n = n * 10U + (uint32_t)(*text - '0');
    }
    *value = n;
    return true;
}

/* Applies one "key = value" of a section; false if either is not understood. */
static bool apply(config_t *cfg, const char *section, const char *key, const char *value)
{
    const bool yes = strcmp(value, "on") == 0 || strcmp(value, "yes") == 0;
    const bool no = strcmp(value, "off") == 0 || strcmp(value, "no") == 0;

    if (strcmp(section, "drivers") == 0) {
        const int i = driver_index(key);
        if (i < 0 || (!yes && !no)) {
            return false;
        }
        cfg->on[i] = yes;
        return true;
    }
    const int i = driver_index(section); /* a section named after a driver holds its settings */
    if (i < 0) {
        return false;
    }
    if (strcmp(key, "speed") == 0 || strcmp(key, "baud") == 0) {
        return number(value, &cfg->speed[i]);
    }
    if (strcmp(key, "loopback") == 0 && (yes || no)) {
        cfg->loopback[i] = yes;
        return true;
    }
    return false;
}

void config_parse(config_t *cfg, const char *text, uint32_t length, config_warn_fn warn)
{
    char section[16] = "";
    const port_driver_t *d;

    memset(cfg, 0, sizeof *cfg);
    for (uint32_t i = 0; i < CONFIG_DRIVERS && (d = port_driver(i)) != NULL; i++) {
        cfg->on[i] = d->default_on;
    }
    const char *end = text != NULL ? text + length : NULL;
    for (const char *line = text; text != NULL && line < end;) {
        const char *next = memchr(line, '\n', (size_t)(end - line));
        const char *stop = next != NULL ? next : end;
        const char *comment = memchr(line, '#', (size_t)(stop - line));
        const char *from = line, *to = comment != NULL ? comment : stop;

        line = next != NULL ? next + 1 : end;
        trim(&from, &to);
        if (from == to) {
            continue;
        }
        const char *equals = memchr(from, '=', (size_t)(to - from));
        if (*from == '[' && to[-1] == ']') {
            copy_word(section, sizeof section, from + 1, to - 1);
            continue;
        }
        char key[24] = "", value[24] = "", message[96];
        if (equals != NULL) {
            copy_word(key, sizeof key, from, equals);
            copy_word(value, sizeof value, equals + 1, to);
        }
        if (equals == NULL || !apply(cfg, section, key, value)) {
            snprintf(message, sizeof message, "embrin.cfg: ignored [%s] %.*s", section,
                     (int)(to - from > 40 ? 40 : to - from), from);
            warn(message);
        }
    }
}

/* True if the space-separated lists have a pin in common. */
static bool share_pin(const char *a, const char *b)
{
    while (*a != '\0') {
        const size_t n = strcspn(a, " ");
        for (const char *p = b; n != 0 && *p != '\0';) {
            const size_t m = strcspn(p, " ");
            if (m == n && memcmp(a, p, n) == 0) {
                return true;
            }
            p += m + (p[m] == ' ');
        }
        a += n + (a[n] == ' ');
    }
    return false;
}

void config_claim_pins(config_t *cfg, config_warn_fn warn)
{
    const port_driver_t *d;

    for (uint32_t i = 1; i < CONFIG_DRIVERS && (d = port_driver(i)) != NULL; i++) {
        for (uint32_t j = 0; j < i && cfg->on[i]; j++) {
            if (cfg->on[j] && share_pin(d->pins, port_driver(j)->pins)) {
                char message[96];
                snprintf(message, sizeof message, "Driver %s not started: %s uses its pins",
                         d->name, port_driver(j)->name);
                warn(message);
                cfg->on[i] = false;
            }
        }
    }
}

bool config_start(void)
{
    static config_t cfg;
    const uint8_t *copy[2];
    uint32_t size[2], length = 0;
    const port_driver_t *d;

    for (uint32_t i = 0; i < 2; i++) {
        copy[i] = port_config(i, &size[i]);
    }
    const char *text = config_newest(copy, size, &length);
    config_parse(&cfg, text, length, port_log);
    config_claim_pins(&cfg, port_log);
    for (uint32_t i = 0; i < CONFIG_DRIVERS && (d = port_driver(i)) != NULL; i++) {
        char message[96];
        const bool ok = cfg.on[i] && port_driver_start(i, cfg.speed[i], cfg.loopback[i]);
        snprintf(message, sizeof message, "Driver %s: %s", d->name,
                 ok ? "on" : cfg.on[i] ? "failed to start" : "off");
        port_log(message);
    }
    return text != NULL;
}
