/* Display (MB1166, NT35510 or OTM8009A panel, DRV-02) and touch. */
#include <string.h>

#include "kyron/port.h"
#include "memmap.h"
#include "port_stm32.h"
#include "stm32h747i_discovery_bus.h"
#include "stm32h747i_discovery_lcd.h"
#include "stm32h747i_discovery_ts.h"

#define WIDTH 800U
#define HEIGHT 480U

static uint16_t *const buffers[2] = {(uint16_t *)FRAMEBUFFER_0, (uint16_t *)FRAMEBUFFER_1};
static unsigned back = 1;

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
    return buffers[back];
}

void port_display_present(void)
{
    (void)HAL_LTDC_SetAddress_NoReload(&hlcd_ltdc, (uint32_t)buffers[back], 0);
    (void)HAL_LTDC_Reload(&hlcd_ltdc, LTDC_RELOAD_VERTICAL_BLANKING);
    uint32_t start = HAL_GetTick();
    while ((hlcd_ltdc.Instance->SRCR & LTDC_SRCR_VBR) != 0 && HAL_GetTick() - start < 50U) {
    }
    back ^= 1U;
    memcpy(buffers[back], buffers[back ^ 1U], WIDTH * HEIGHT * 2U);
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

bool port_touch(uint16_t *x, uint16_t *y)
{
    static bool down;
    TS_State_t state = {0};

    if (!__HAL_RCC_I2C4_IS_CLK_ENABLED()) {
        restore_touch_bus();
    }
    if (BSP_TS_GetState(0, &state) != BSP_ERROR_NONE) {
        restore_touch_bus();
        return false;
    }
    bool pressed = state.TouchDetected != 0;
    bool is_new = pressed && !down;
    down = pressed;
    if (is_new) {
        *x = (uint16_t)state.TouchX;
        *y = (uint16_t)(HEIGHT - 1U - state.TouchY); /* the controller counts from the bottom */
    }
    return is_new;
}

void LTDC_IRQHandler(void)    { HAL_LTDC_IRQHandler(&hlcd_ltdc); }
void LTDC_ER_IRQHandler(void) { HAL_LTDC_IRQHandler(&hlcd_ltdc); }
void DMA2D_IRQHandler(void)   { HAL_DMA2D_IRQHandler(&hlcd_dma2d); }
void DSI_IRQHandler(void)     { HAL_DSI_IRQHandler(&hlcd_dsi); }
