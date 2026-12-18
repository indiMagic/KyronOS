/* Host test: every run of Pod blocks is fenced exactly, with the regions there are.
 * gcc -std=c11 -Ihardware/stm32h747-disco/src tests/test_mpu_cover.c -o test && ./test */
#include <assert.h>
#include <stdio.h>

#include "mpu_cover.h"

#define BLOCK 0x20000U
#define BLOCKS 808U

int main(void)
{
    uint32_t most = 0;

    for (uint32_t first = 0; first < BLOCKS; first++) {
        for (uint32_t count = 1; first + count <= BLOCKS; count++) {
            mpu_piece_t p[8];
            const uint32_t n = mpu_cover(first, count, BLOCK, p, 8);
            assert(n != 0);
            most = n > most ? n : most;
            /* The enabled eighths follow each other from the first byte to the last. */
            uint32_t at = first * BLOCK;
            for (uint32_t i = 0; i < n; i++) {
                const uint32_t eighth = p[i].size / 8U;
                assert((p[i].size & (p[i].size - 1U)) == 0 && p[i].offset % p[i].size == 0);
                for (uint32_t e = 0; e < 8; e++) {
                    if ((p[i].disabled & (1U << e)) == 0) {
                        assert(p[i].offset + e * eighth == at);
                        at += eighth;
                    }
                }
            }
            assert(at == (first + count) * BLOCK);
        }
    }
    printf("mpu_cover: all tests passed, at most %u regions\n", (unsigned)most);
    return 0;
}
