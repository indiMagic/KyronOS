/* Host test: embrin.cfg copies, parsing and pin conflicts.
 * gcc -std=c11 -Ikernel/include -Ikernel/services/config tests/test_config.c
 *     kernel/services/config/config.c -o test && ./test */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "config.h"

static const port_driver_t drivers[] = {
    {"uart", "PJ8 PJ9", false}, {"pwm", "PF8 PJ7", false}, {"gpio", "PJ7 PJ0", false},
    {"mic", "PE2", true},       {"usb", "", true},
};
static int warnings, started;
static uint32_t uart_speed;
static uint8_t flash[2][256];

const port_driver_t *port_driver(uint32_t i) { return i < 5 ? &drivers[i] : NULL; }
bool port_driver_start(uint32_t i, uint32_t speed, bool loopback)
{
    started |= 1 << i;
    if (i == 0) {
        uart_speed = speed + loopback;
    }
    return true;
}
const uint8_t *port_config(uint32_t copy, uint32_t *size) { *size = sizeof flash[0]; return flash[copy]; }
void port_log(const char *line) { (void)line; }
static void warn(const char *line) { (void)line; warnings++; }

static void store(int copy, uint32_t sequence, const char *text)
{
    config_header_t h = {CONFIG_MAGIC, sequence, (uint32_t)strlen(text), 0};
    uint32_t crc = 0xFFFFFFFFU;
    for (const char *p = text; *p != '\0'; p++) {
        crc ^= (uint8_t)*p;
        for (int i = 0; i < 8; i++) {
            crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1U)));
        }
    }
    h.crc32 = ~crc;
    memcpy(flash[copy], &h, sizeof h);
    memcpy(flash[copy] + sizeof h, text, h.length);
}

int main(void)
{
    config_t c;
    const char *text = "# comment\r\n[drivers]\r\nuart = on\r\nmic=off  # quiet\r\nwarp = on\r\n"
                       "pwm = maybe\n[uart]\nbaud = 9600\nloopback = yes\nnonsense\n[uart]\nspeed = fast";
    config_parse(&c, text, (uint32_t)strlen(text), warn);
    assert(c.on[0] && !c.on[1] && !c.on[3] && c.on[4]);
    assert(c.speed[0] == 9600 && c.loopback[0]);
    assert(warnings == 4); /* warp, maybe, nonsense, fast */
    config_parse(&c, NULL, 0, warn);
    assert(!c.on[0] && c.on[3] && c.on[4]);

    /* pwm is listed before gpio, so it keeps PJ7 (PIN-02). */
    warnings = 0;
    c.on[1] = c.on[2] = true;
    config_claim_pins(&c, warn);
    assert(c.on[1] && !c.on[2] && warnings == 1);

    const uint8_t *const copy[2] = {flash[0], flash[1]};
    const uint32_t size[2] = {sizeof flash[0], sizeof flash[1]};
    uint32_t length;
    memset(flash, 0xFF, sizeof flash);
    assert(config_newest(copy, size, &length) == NULL);
    assert(!config_start() && started == ((1 << 3) | (1 << 4)));
    store(0, 1, "[drivers]\nuart = on\n");
    store(1, 2, "[drivers]\nuart = on\n[uart]\nbaud = 1200\n");
    started = 0;
    assert(config_start() && uart_speed == 1200 && (started & 1));
    flash[1][20] ^= 1; /* the newer copy is damaged: the older one is used */
    assert(config_start() && uart_speed == 0);
    puts("config: all tests passed");
    return 0;
}
