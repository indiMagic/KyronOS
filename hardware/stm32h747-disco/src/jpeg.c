/* Pictures through the chip's JPEG decoder: it gives blocks of brightness and colour, which
 * Chrom-ART turns into pixels on the canvas. Used with registers, and only while asked. */
#include <string.h>

#include "board.h"
#include "embrin/port.h"
#include "memmap.h"

#define CANVAS_W 800U
#define CANVAS_H 480U
#define TIMEOUT_MS 200U

/* Decodes into the block buffer; returns false for anything that does not fit. */
static bool decode(const uint8_t *jpeg, uint32_t len, uint32_t max_w, uint32_t max_h,
                   uint32_t *width, uint32_t *height, uint32_t *sampling)
{
    uint32_t *out = (uint32_t *)JPEG_MCU_ADDR;
    const uint32_t room = JPEG_MCU_SIZE / 4U;
    uint32_t given = 0, taken = 0;
    bool known = false;

    __HAL_RCC_JPGDECEN_CLK_ENABLE();
    /* Nothing of the last picture, such as its finished flag, may be left. */
    __HAL_RCC_JPGDECRST_FORCE_RESET();
    __HAL_RCC_JPGDECRST_RELEASE_RESET();
    JPEG->CR = JPEG_CR_JCEN;
    JPEG->CONFR0 = 0;
    JPEG->CR |= JPEG_CR_IFF | JPEG_CR_OFF; /* empty both FIFOs */
    JPEG->CFR = JPEG_CFR_CEOCF | JPEG_CFR_CHPDF;
    JPEG->CONFR1 = JPEG_CONFR1_DE | JPEG_CONFR1_HDR;
    JPEG->CONFR0 = JPEG_CONFR0_START;

    const uint32_t start = HAL_GetTick();
    for (;;) {
        const uint32_t status = JPEG->SR;

        if (!known && (status & JPEG_SR_HPDF) != 0) {
            const uint32_t confr1 = JPEG->CONFR1, y = JPEG->CONFR4;
            const uint32_t h = (y >> 12) & 15U, v = (y >> 8) & 15U;
            *width = JPEG->CONFR3 >> 16;
            *height = confr1 >> 16;
            *sampling = h == 2U && v == 2U ? 2U : h == 2U && v == 1U ? 1U : 0U;
            /* Three components, colour sampled in one of the usual ways, whole blocks. */
            if ((confr1 & 3U) != 2U || (*sampling == 0U && (h != 1U || v != 1U)) ||
                *width == 0U || *height == 0U || *width > max_w || *height > max_h ||
                *width % 16U != 0U || *height % 16U != 0U) {
                return false;
            }
            known = true;
            JPEG->CFR = JPEG_CFR_CHPDF;
        }
        if ((status & JPEG_SR_OFTF) != 0) {
            if (taken + 8U > room) {
                return false;
            }
            for (int i = 0; i < 8; i++) {
                out[taken++] = JPEG->DOR;
            }
        } else if ((status & JPEG_SR_OFNEF) != 0) {
            if (taken >= room) {
                return false;
            }
            out[taken++] = JPEG->DOR;
        } else if ((status & JPEG_SR_EOCF) != 0) {
            return known;
        }
        if ((status & JPEG_SR_IFNFF) != 0) {
            uint32_t word = 0;
            if (given < len) {
                memcpy(&word, jpeg + given, len - given < 4U ? len - given : 4U);
                given += 4U;
            }
            JPEG->DIR = word; /* zeros after the end: the decoder stops at the end marker */
        }
        if (HAL_GetTick() - start > TIMEOUT_MS) {
            return false;
        }
    }
}

int32_t port_picture_decode(const uint8_t *jpeg, uint32_t len, uint32_t x, uint32_t y,
                            uint32_t max_w, uint32_t max_h)
{
    uint32_t width = 0, height = 0, sampling = 0;

    if (x >= CANVAS_W || y >= CANVAS_H || len < 4U) {
        return -1;
    }
    max_w = max_w < CANVAS_W - x ? max_w : CANVAS_W - x;
    max_h = max_h < CANVAS_H - y ? max_h : CANVAS_H - y;
    const bool ok = decode(jpeg, len, max_w, max_h, &width, &height, &sampling);
    JPEG->CONFR0 = 0;
    JPEG->CR = 0;
    if (!ok) {
        return -1;
    }

    uint16_t *to = (uint16_t *)CANVAS_ADDR + y * CANVAS_W + x;
    __DSB();
    DMA2D->CR = DMA2D_CR_MODE_0; /* memory to memory with format conversion */
    DMA2D->FGMAR = JPEG_MCU_ADDR;
    DMA2D->FGOR = 0;
    DMA2D->FGPFCCR = 0xBU | (sampling << 18); /* YCbCr in the decoder's block order */
    DMA2D->OPFCCR = 2U;                       /* RGB565 */
    DMA2D->OMAR = (uint32_t)to;
    DMA2D->OOR = CANVAS_W - width;
    DMA2D->NLR = (width << 16) | height;
    DMA2D->IFCR = 0x3FU;
    DMA2D->CR |= DMA2D_CR_START;
    const uint32_t start = HAL_GetTick();
    while ((DMA2D->ISR & (DMA2D_ISR_TCIF | DMA2D_ISR_TEIF | DMA2D_ISR_CEIF)) == 0) {
        if (HAL_GetTick() - start > TIMEOUT_MS) {
            DMA2D->CR = 0;
            return -1;
        }
    }
    const bool done = (DMA2D->ISR & DMA2D_ISR_TCIF) != 0;
    DMA2D->IFCR = 0x3FU;
    /* The processor must not show what it remembers of the pixels that were there before. */
    for (uint32_t row = 0; row < height; row++) {
        SCB_InvalidateDCache_by_Addr((uint32_t *)(void *)(to + row * CANVAS_W), (int32_t)(width * 2U));
    }
    return done ? (int32_t)((width << 16) | height) : -1;
}
