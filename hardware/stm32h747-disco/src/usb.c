/* USB flash drive on the CN1 connector (USB OTG HS with its external PHY), read only, through
 * ST's USB Host library. It runs only while the Menu is using it. */
#include "usb.h"

#include "usbh_core.h"
#include "usbh_msc.h"

#define CONNECT_MS 3000U /* a drive must show itself within this */
#define READY_MS 10000U  /* and be ready to read within this */

static HCD_HandleTypeDef hcd;
static USBH_HandleTypeDef host;
static bool running;

void *usbh_static_alloc(size_t size)
{
    static MSC_HandleTypeDef state;
    return size <= sizeof state ? &state : NULL;
}

/* ---- the controller's pins, clock and interrupt ---- */

void HAL_HCD_MspInit(HCD_HandleTypeDef *h)
{
    static const struct {
        GPIO_TypeDef *port;
        uint16_t pins;
    } pins[] = {
        {GPIOA, GPIO_PIN_3 | GPIO_PIN_5},
        {GPIOB, GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_5 | GPIO_PIN_10 | GPIO_PIN_11 | GPIO_PIN_12 |
                    GPIO_PIN_13},
        {GPIOC, GPIO_PIN_0},
        {GPIOH, GPIO_PIN_4},
        {GPIOI, GPIO_PIN_11},
    };
    GPIO_InitTypeDef g = {0};

    (void)h;
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOH_CLK_ENABLE();
    __HAL_RCC_GPIOI_CLK_ENABLE();
    g.Mode = GPIO_MODE_AF_PP;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    g.Alternate = GPIO_AF10_OTG1_HS;
    for (uint32_t i = 0; i < sizeof pins / sizeof pins[0]; i++) {
        g.Pin = pins[i].pins;
        HAL_GPIO_Init(pins[i].port, &g);
    }
    __HAL_RCC_USB1_OTG_HS_ULPI_CLK_ENABLE();
    __HAL_RCC_USB1_OTG_HS_CLK_ENABLE();
    HAL_NVIC_SetPriority(OTG_HS_IRQn, 6, 0);
    HAL_NVIC_EnableIRQ(OTG_HS_IRQn);
}

void HAL_HCD_MspDeInit(HCD_HandleTypeDef *h)
{
    (void)h;
    HAL_NVIC_DisableIRQ(OTG_HS_IRQn);
    __HAL_RCC_USB1_OTG_HS_CLK_DISABLE();
    __HAL_RCC_USB1_OTG_HS_ULPI_CLK_DISABLE();
}

void OTG_HS_IRQHandler(void)
{
    HAL_HCD_IRQHandler(&hcd);
}

/* ---- the controller tells the library ---- */

void HAL_HCD_SOF_Callback(HCD_HandleTypeDef *h) { USBH_LL_IncTimer(h->pData); }
void HAL_HCD_Connect_Callback(HCD_HandleTypeDef *h) { (void)USBH_LL_Connect(h->pData); }
void HAL_HCD_Disconnect_Callback(HCD_HandleTypeDef *h) { (void)USBH_LL_Disconnect(h->pData); }
void HAL_HCD_PortEnabled_Callback(HCD_HandleTypeDef *h) { USBH_LL_PortEnabled(h->pData); }
void HAL_HCD_PortDisabled_Callback(HCD_HandleTypeDef *h) { USBH_LL_PortDisabled(h->pData); }

/* ---- the library drives the controller ---- */

USBH_StatusTypeDef USBH_LL_Init(USBH_HandleTypeDef *phost)
{
    hcd.Instance = USB1_OTG_HS;
    hcd.Init.Host_channels = 11;
    hcd.Init.dma_enable = 0;
    hcd.Init.low_power_enable = 0;
    hcd.Init.phy_itface = HCD_PHY_ULPI;
    hcd.Init.Sof_enable = 0;
    hcd.Init.speed = HCD_SPEED_HIGH;
    hcd.Init.vbus_sensing_enable = 0;
    hcd.Init.use_external_vbus = 1;
    hcd.Init.lpm_enable = 0;
    hcd.pData = phost;
    phost->pData = &hcd;
    if (HAL_HCD_Init(&hcd) != HAL_OK) {
        return USBH_FAIL;
    }
    USBH_LL_SetTimer(phost, HAL_HCD_GetCurrentFrame(&hcd));
    return USBH_OK;
}

USBH_StatusTypeDef USBH_LL_DeInit(USBH_HandleTypeDef *phost)
{
    (void)HAL_HCD_DeInit(phost->pData);
    return USBH_OK;
}

USBH_StatusTypeDef USBH_LL_Start(USBH_HandleTypeDef *phost)
{
    (void)HAL_HCD_Start(phost->pData);
    return USBH_OK;
}

USBH_StatusTypeDef USBH_LL_Stop(USBH_HandleTypeDef *phost)
{
    (void)HAL_HCD_Stop(phost->pData);
    return USBH_OK;
}

USBH_SpeedTypeDef USBH_LL_GetSpeed(USBH_HandleTypeDef *phost)
{
    const uint32_t speed = HAL_HCD_GetCurrentSpeed(phost->pData);
    return speed == 0U ? USBH_SPEED_HIGH : speed == 2U ? USBH_SPEED_LOW : USBH_SPEED_FULL;
}

USBH_StatusTypeDef USBH_LL_ResetPort(USBH_HandleTypeDef *phost)
{
    (void)HAL_HCD_ResetPort(phost->pData);
    return USBH_OK;
}

uint32_t USBH_LL_GetLastXferSize(USBH_HandleTypeDef *phost, uint8_t pipe)
{
    return HAL_HCD_HC_GetXferCount(phost->pData, pipe);
}

USBH_StatusTypeDef USBH_LL_OpenPipe(USBH_HandleTypeDef *phost, uint8_t pipe, uint8_t epnum,
                                    uint8_t address, uint8_t speed, uint8_t type, uint16_t mps)
{
    (void)HAL_HCD_HC_Init(phost->pData, pipe, epnum, address, speed, type, mps);
    return USBH_OK;
}

USBH_StatusTypeDef USBH_LL_ClosePipe(USBH_HandleTypeDef *phost, uint8_t pipe)
{
    (void)HAL_HCD_HC_Halt(phost->pData, pipe);
    return USBH_OK;
}

USBH_StatusTypeDef USBH_LL_ActivatePipe(USBH_HandleTypeDef *phost, uint8_t pipe)
{
    (void)phost;
    (void)pipe;
    return USBH_OK;
}

USBH_StatusTypeDef USBH_LL_SubmitURB(USBH_HandleTypeDef *phost, uint8_t pipe, uint8_t direction,
                                     uint8_t type, uint8_t token, uint8_t *buffer,
                                     uint16_t length, uint8_t do_ping)
{
    (void)HAL_HCD_HC_SubmitRequest(phost->pData, pipe, direction, type, token, buffer, length,
                                   do_ping);
    return USBH_OK;
}

USBH_URBStateTypeDef USBH_LL_GetURBState(USBH_HandleTypeDef *phost, uint8_t pipe)
{
    return (USBH_URBStateTypeDef)HAL_HCD_HC_GetURBState(phost->pData, pipe);
}

/* The board's power switch for the connector needs nothing from us; allow it to settle. */
USBH_StatusTypeDef USBH_LL_DriverVBUS(USBH_HandleTypeDef *phost, uint8_t state)
{
    (void)phost;
    (void)state;
    HAL_Delay(200);
    return USBH_OK;
}

USBH_StatusTypeDef USBH_LL_SetToggle(USBH_HandleTypeDef *phost, uint8_t pipe, uint8_t toggle)
{
    (void)phost;
    if (hcd.hc[pipe].ep_is_in) {
        hcd.hc[pipe].toggle_in = toggle;
    } else {
        hcd.hc[pipe].toggle_out = toggle;
    }
    return USBH_OK;
}

uint8_t USBH_LL_GetToggle(USBH_HandleTypeDef *phost, uint8_t pipe)
{
    (void)phost;
    return hcd.hc[pipe].ep_is_in ? hcd.hc[pipe].toggle_in : hcd.hc[pipe].toggle_out;
}

void USBH_Delay(uint32_t ms)
{
    HAL_Delay(ms);
}

/* ---- what media.c calls ---- */

static void user_process(USBH_HandleTypeDef *phost, uint8_t id)
{
    (void)phost;
    (void)id;
}

void usb_close(void)
{
    if (running) {
        (void)USBH_Stop(&host);
        (void)USBH_DeInit(&host);
        running = false;
    }
}

const char *usb_open(void)
{
    RCC_PeriphCLKInitTypeDef clock = {0};

    usb_close(); /* the drive may have been changed */
    __HAL_RCC_HSI48_ENABLE();
    while (__HAL_RCC_GET_FLAG(RCC_FLAG_HSI48RDY) == 0U) {
    }
    clock.PeriphClockSelection = RCC_PERIPHCLK_USB;
    clock.UsbClockSelection = RCC_USBCLKSOURCE_HSI48;
    if (HAL_RCCEx_PeriphCLKConfig(&clock) != HAL_OK) {
        return "No USB clock";
    }
    HAL_PWREx_EnableUSBVoltageDetector();
    running = true;
    if (USBH_Init(&host, user_process, 0) != USBH_OK ||
        USBH_RegisterClass(&host, USBH_MSC_CLASS) != USBH_OK || USBH_Start(&host) != USBH_OK) {
        usb_close();
        return "The USB port did not start";
    }

    const uint32_t start = HAL_GetTick();
    for (;;) {
        (void)USBH_Process(&host);
        const uint32_t waited = HAL_GetTick() - start;
        if (host.gState == HOST_CLASS && USBH_MSC_IsReady(&host) &&
            USBH_MSC_UnitIsReady(&host, 0)) {
            break;
        }
        if (!host.device.is_connected && waited > CONNECT_MS) {
            usb_close();
            return "No USB drive connected";
        }
        if (waited > READY_MS) {
            usb_close();
            return "The USB device is not a drive that can be read";
        }
    }
    MSC_LUNTypeDef info;
    if (USBH_MSC_GetLUNInfo(&host, 0, &info) != USBH_OK || info.capacity.block_size != 512U) {
        usb_close();
        return "The drive does not use 512-byte sectors";
    }
    return NULL;
}

bool usb_read(uint32_t sector, uint8_t *buffer)
{
    static uint32_t aligned[512 / 4];

    if (!running || USBH_MSC_Read(&host, 0, sector, (uint8_t *)aligned, 1) != USBH_OK) {
        return false;
    }
    memcpy(buffer, aligned, sizeof aligned);
    return true;
}

bool usb_read_many(uint32_t sector, uint8_t *buffer, uint32_t count)
{
    while (running && count > 0) {
        const uint32_t n = count < 64U ? count : 64U;
        if (USBH_MSC_Read(&host, 0, sector, buffer, n) != USBH_OK) {
            return false;
        }
        sector += n;
        buffer += n * 512U;
        count -= n;
    }
    return running && count == 0;
}
