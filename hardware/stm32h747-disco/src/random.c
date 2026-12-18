/* Random numbers from the chip's hardware generator (RNG), for TLS keys and nonces. The generator is
 * switched on at the first request and runs from the 48 MHz internal oscillator. */
#include <string.h>

#include "board.h"
#include "embrin/port.h"
#include "stm32h7xx.h"

#define RNG_WAIT_LOOPS 200000U

static bool ready;

static bool start(void)
{
    RCC->CR |= RCC_CR_HSI48ON;
    for (uint32_t i = 0; (RCC->CR & RCC_CR_HSI48RDY) == 0; i++) {
        if (i > RNG_WAIT_LOOPS) {
            return false;
        }
    }
    RCC->D2CCIP2R &= ~RCC_D2CCIP2R_RNGSEL; /* 0: HSI48 */
    RCC->AHB2ENR |= RCC_AHB2ENR_RNGEN;
    (void)RCC->AHB2ENR;
    RNG->CR = RNG_CR_RNGEN;
    ready = true;
    return true;
}

bool port_random(void *out, uint32_t length)
{
    uint8_t *p = out;

    if (!ready && !start()) {
        return false;
    }
    while (length > 0) {
        uint32_t i = 0;
        while ((RNG->SR & RNG_SR_DRDY) == 0) {
            if ((RNG->SR & (RNG_SR_SEIS | RNG_SR_CEIS)) != 0) { /* seed or clock error: restart */
                RNG->SR = 0;
                RNG->CR = 0;
                RNG->CR = RNG_CR_RNGEN;
            }
            if (++i > RNG_WAIT_LOOPS) {
                return false;
            }
        }
        const uint32_t word = RNG->DR;
        const uint32_t n = length < 4U ? length : 4U;
        memcpy(p, &word, n);
        p += n;
        length -= n;
    }
    return true;
}
