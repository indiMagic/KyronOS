/* Covers a run of equal blocks with memory protection regions, exactly. A region is a power of
 * two in size, starts on a multiple of it, and its eighths can be switched off one by one.
 * Plain C, tested on the PC (tests/test_mpu_cover.c). */
#ifndef MPU_COVER_H
#define MPU_COVER_H

#include <stdint.h>

typedef struct {
    uint32_t offset;  /* where the region starts, from the start of the blocks' area */
    uint32_t size;    /* a power of two */
    uint8_t disabled; /* a bit for each eighth that is outside the run */
} mpu_piece_t;

/* Fills "pieces" for blocks [first, first + count); returns how many, or 0 if more than "max"
 * would be needed. "block" is a power of two of at least 32 bytes, and the area starts on a
 * multiple of every region size used. */
static inline uint32_t mpu_cover(uint32_t first, uint32_t count, uint32_t block, mpu_piece_t *pieces,
                                 uint32_t max)
{
    uint32_t at = first * block, used = 0;
    const uint32_t end = at + count * block;

    while (at < end) {
        uint32_t best = 0;
        if (used == max) {
            return 0;
        }
        for (uint32_t size = block; size != 0 && size <= 0x80000000U; size *= 2U) {
            const uint32_t eighth = size / 8U, base = at - at % size;
            if (at % eighth != 0) {
                continue;
            }
            uint32_t stop = end - base < size ? end : base + size;
            stop -= (stop - base) % eighth;
            if (stop <= at || stop - at <= best) {
                continue;
            }
            best = stop - at;
            uint32_t enabled = 0;
            for (uint32_t i = (at - base) / eighth; i < (stop - base) / eighth; i++) {
                enabled |= 1U << i;
            }
            pieces[used] = (mpu_piece_t){base, size, (uint8_t)~enabled};
        }
        if (best == 0) {
            return 0;
        }
        at += best;
        used++;
    }
    return used;
}

#endif
