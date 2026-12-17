/* Native ARM system call stubs, linked into every Pod. */
#include "kyron/kgate.h"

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
