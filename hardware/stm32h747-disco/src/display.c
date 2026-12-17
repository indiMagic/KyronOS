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
#define TILE 16U

/* The panel is 480 wide and 800 high. It can turn a landscape picture itself, but then a new
 * frame crosses its refresh sideways and moving pictures show a slanted split. So the panel
 * runs upright, everything is drawn on a landscape canvas, and showing a frame turns it. */
static uint16_t *const canvas = (uint16_t *)CANVAS_ADDR;
static uint16_t *const scan[2] = {(uint16_t *)FRAMEBUFFER_0, (uint16_t *)FRAMEBUFFER_1};
static unsigned back = 1;
static bool swapping;                          /* a swap was asked for and may not be done */
static uint32_t last_top, last_end = HEIGHT;   /* the rows the other scan buffer got last */

bool port_display_init(void)
{
    memset(canvas, 0, WIDTH * HEIGHT * 2U);
    memset(scan[0], 0, WIDTH * HEIGHT * 2U);
    memset(scan[1], 0, WIDTH * HEIGHT * 2U);
    /* LTDC starts at FRAMEBUFFER_0, the BSP's default layer address. */
    return BSP_LCD_InitEx(0, LCD_ORIENTATION_PORTRAIT, LCD_PIXEL_FORMAT_RGB565,
                          HEIGHT, WIDTH) == BSP_ERROR_NONE;
}

uint16_t *port_display_buffer(uint16_t *width, uint16_t *height)
{
    *width = WIDTH;
    *height = HEIGHT;
    return canvas;
}

/* Turns rows top..end of the canvas into a scan buffer, where they are columns. Works in
 * tiles, so that both reading and writing go through memory in whole runs. */
static void turn_rows(uint16_t *to, uint32_t top, uint32_t end)
{
    uint32_t tile[TILE][TILE / 2U]; /* two pixels to a word, one row per screen column */

    for (uint32_t y0 = top - top % TILE; y0 < end; y0 += TILE) {
        for (uint32_t x0 = 0; x0 < WIDTH; x0 += TILE) {
            for (uint32_t j = 0; j < TILE; j++) {
                const uint16_t *from = canvas + (y0 + j) * WIDTH + x0;
                uint32_t column = TILE - 1U - j; /* the bottom row comes first */
                for (uint32_t i = 0; i < TILE; i++) {
                    ((uint16_t *)tile[i])[column] = from[i];
                }
            }
            for (uint32_t i = 0; i < TILE; i++) {
                memcpy(to + (x0 + i) * HEIGHT + (HEIGHT - TILE - y0), tile[i], TILE * 2U);
            }
        }
    }
}

/* Shows the drawn frame at the screen's next refresh. */
void port_display_present_rows(uint16_t y, uint16_t rows)
{
    uint32_t top = y < HEIGHT ? y : HEIGHT;
    uint32_t end = rows > HEIGHT - top ? HEIGHT : top + rows;

    /* rows 0 does not say what was drawn (a scrolling frame), so take it all. */
    if (rows == 0) {
        top = 0;
        end = HEIGHT;
    }

    /* Nothing may write to the buffer that is still on the screen. */
    uint32_t start = HAL_GetTick();
    while (swapping && (hlcd_ltdc.Instance->SRCR & LTDC_SRCR_VBR) != 0
           && HAL_GetTick() - start < 50U) {
    }
    /* This buffer also missed what the other one got last time. */
    uint32_t from = top < last_top ? top : last_top;
    uint32_t to = end > last_end ? end : last_end;
    turn_rows(scan[back], from, to);
    last_top = top;
    last_end = end;

    __DSB();
    (void)HAL_LTDC_SetAddress_NoReload(&hlcd_ltdc, (uint32_t)scan[back], 0);
    (void)HAL_LTDC_Reload(&hlcd_ltdc, LTDC_RELOAD_VERTICAL_BLANKING);
    back ^= 1U;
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
