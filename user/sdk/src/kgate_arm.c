/* Native ARM system call stubs, linked into every Pod. */
#include "embrin/kgate.h"

#define KG_STR2(x) #x
#define KG_STR(x) KG_STR2(x)

static inline uint32_t kg_call(uint32_t number, uint32_t a0, uint32_t a1)
{
    register uint32_t r0 __asm__("r0") = a0;
    register uint32_t r1 __asm__("r1") = a1;
    register uint32_t r12 __asm__("r12") = number;

    __asm__ volatile("svc #" KG_STR(KG_SVC) : "+r"(r0) : "r"(r1), "r"(r12) : "memory");
    return r0;
}

uint32_t kg_version(void)        { return kg_call(KG_CALL_VERSION, 0, 0); }
uint32_t kg_time_ms(void)        { return kg_call(KG_CALL_TIME_MS, 0, 0); }
void kg_sleep_ms(uint32_t ms)    { (void)kg_call(KG_CALL_SLEEP_MS, ms, 0); }

int32_t kg_log(const char *text, uint32_t len)
{
    return (int32_t)kg_call(KG_CALL_LOG, (uint32_t)text, len);
}

_Noreturn void kg_exit(int32_t code)
{
    (void)kg_call(KG_CALL_EXIT, (uint32_t)code, 0);
    for (;;) {
    }
}

uint32_t kg_screen_size(void)    { return kg_call(KG_CALL_SCREEN_SIZE, 0, 0); }

int32_t kg_fill_rect(int x, int y, int w, int h, uint16_t color)
{
    const kg_draw_t d = {(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, color, 0, 0};

    return (int32_t)kg_call(KG_CALL_FILL, (uint32_t)&d, 0);
}

int32_t kg_draw_text(int x, int y, const char *text, uint32_t len, uint16_t color)
{
    const kg_draw_t d = {(int16_t)x, (int16_t)y, 0, 0, color, (uint16_t)len, (uint32_t)text};

    return (int32_t)kg_call(KG_CALL_TEXT, (uint32_t)&d, 0);
}

uint32_t kg_touch(void)          { return kg_call(KG_CALL_TOUCH, 0, 0); }

int32_t kg_sensor(uint32_t id, void *out)
{
    return (int32_t)kg_call(KG_CALL_SENSOR, id, (uint32_t)out);
}

int32_t kg_blit(int x, int y, int w, int h, const uint16_t *pixels, int stride)
{
    const kg_blit_t b = {(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, (uint16_t)stride, 0,
                         (uint32_t)pixels};

    return (int32_t)kg_call(KG_CALL_BLIT, (uint32_t)&b, 0);
}
