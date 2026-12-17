/* Display (MB1166, NT35510 or OTM8009A panel, DRV-02) and touch. */
#include <stdbool.h>
#include <string.h>

#include "embrin/port.h"
#include "memmap.h"
#include "port_stm32.h"
#include "stm32h747i_discovery_bus.h"
#include "stm32h747i_discovery_lcd.h"
#include "stm32h747i_discovery_ts.h"

#define WIDTH 800U
#define HEIGHT 480U

static uint16_t *const buffers[2] = {(uint16_t *)FRAMEBUFFER_0, (uint16_t *)FRAMEBUFFER_1};
static unsigned back = 1;
static bool swapping;                 /* a swap was asked for and not yet finished */
static uint32_t stale_y, stale_rows;  /* rows the new back buffer is behind by */

static void finish_swap(void);

bool port_display_init(void)
{
    memset(buffers[0], 0, WIDTH * HEIGHT * 2U);
    memset(buffers[1], 0, WIDTH * HEIGHT * 2U);
    /* LTDC starts at FRAMEBUFFER_0, the BSP's default layer address. */
    return BSP_LCD_InitEx(0, LCD_ORIENTATION_LANDSCAPE, LCD_PIXEL_FORMAT_RGB565,
                          WIDTH, HEIGHT) == BSP_ERROR_NONE;
}

uint16_t *port_display_buffer(uint16_t *width, uint16_t *height)
{
    *width = WIDTH;
    *height = HEIGHT;
    finish_swap(); /* nothing may draw on a buffer that is still on the screen */
    return buffers[back];
}

/* Chrom-ART copy of some rows of a frame (GFX-03). */
static void copy_rows(const uint16_t *from, uint16_t *to, uint32_t rows)
{
    __HAL_RCC_DMA2D_CLK_ENABLE();
    DMA2D->CR = DMA2D_M2M;
    DMA2D->FGMAR = (uint32_t)from;
    DMA2D->OMAR = (uint32_t)to;
    DMA2D->FGOR = 0;
    DMA2D->OOR = 0;
    DMA2D->FGPFCCR = DMA2D_INPUT_RGB565;
    DMA2D->OPFCCR = DMA2D_OUTPUT_RGB565;
    DMA2D->NLR = (WIDTH << DMA2D_NLR_PL_Pos) | rows;
    DMA2D->CR |= DMA2D_CR_START;
    uint32_t start = HAL_GetTick();
    while ((DMA2D->CR & DMA2D_CR_START) != 0 && HAL_GetTick() - start < 50U) {
    }
}

/* Waits for the screen to take the new picture, at its next refresh, then brings the other
 * buffer up to date where it differs. Done only when that buffer is wanted again, usually a
 * whole tick later, so the wait does not take time from a running Pod. */
static void finish_swap(void)
{
    if (!swapping) {
        return;
    }
    uint32_t start = HAL_GetTick();
    while ((hlcd_ltdc.Instance->SRCR & LTDC_SRCR_VBR) != 0 && HAL_GetTick() - start < 50U) {
    }
    swapping = false;
    if (stale_rows != 0) {
        copy_rows(buffers[back ^ 1U] + stale_y * WIDTH, buffers[back] + stale_y * WIDTH, stale_rows);
        /* Chrom-ART wrote behind the cache's back (GFX-06). */
        SCB_InvalidateDCache_by_Addr((uint32_t *)(buffers[back] + stale_y * WIDTH),
                                     (int32_t)(stale_rows * WIDTH * 2U));
    }
}

/* Shows the drawn frame. */
void port_display_present_rows(uint16_t y, uint16_t rows)
{
    finish_swap();
    __DSB();
    (void)HAL_LTDC_SetAddress_NoReload(&hlcd_ltdc, (uint32_t)buffers[back], 0);
    (void)HAL_LTDC_Reload(&hlcd_ltdc, LTDC_RELOAD_VERTICAL_BLANKING);
    back ^= 1U;
    stale_y = y;
    stale_rows = y < HEIGHT ? (rows > HEIGHT - y ? HEIGHT - y : rows) : 0U;
    swapping = true;
}

void port_display_present(void)
{
    port_display_present_rows(0, HEIGHT);
}

bool port_touch_init(void)
{
    TS_Init_t init = {0};

    init.Width = WIDTH;
    init.Height = HEIGHT;
    init.Orientation = TS_SWAP_XY;
    init.Accuracy = 5;
    return BSP_TS_Init(0, &init) == BSP_ERROR_NONE;
}

/* A debugger connecting while the system runs (push-pod) has been seen to leave the I2C4
 * clock switched off, after which every transfer waits out its full timeout. */
static void restore_touch_bus(void)
{
    __HAL_RCC_I2C4_CLK_ENABLE();
    __HAL_RCC_I2C4_FORCE_RESET();
    __HAL_RCC_I2C4_RELEASE_RESET();
    hbus_i2c4.State = HAL_I2C_STATE_RESET;
    (void)HAL_I2C_Init(&hbus_i2c4);
}

bool port_touch_state(uint16_t *x, uint16_t *y)
{
    TS_State_t state = {0};

    if (!__HAL_RCC_I2C4_IS_CLK_ENABLED()) {
        restore_touch_bus();
    }
    if (BSP_TS_GetState(0, &state) != BSP_ERROR_NONE) {
        restore_touch_bus();
        return false;
    }
    if (state.TouchDetected == 0) {
        return false;
    }
    *x = (uint16_t)state.TouchX;
    *y = (uint16_t)(HEIGHT - 1U - state.TouchY); /* the controller counts from the bottom */
    return true;
}

bool port_touch(uint16_t *x, uint16_t *y)
{
    static bool down;
    bool pressed = port_touch_state(x, y);
    bool is_new = pressed && !down;

    down = pressed;
    return is_new;
}

void LTDC_IRQHandler(void)    { HAL_LTDC_IRQHandler(&hlcd_ltdc); }
void LTDC_ER_IRQHandler(void) { HAL_LTDC_IRQHandler(&hlcd_ltdc); }
void DMA2D_IRQHandler(void)   { HAL_DMA2D_IRQHandler(&hlcd_dma2d); }
void DSI_IRQHandler(void)     { HAL_DSI_IRQHandler(&hlcd_dsi); }
