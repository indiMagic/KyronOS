/* The drivers embrin.cfg can switch, and the header-pin buses behind KG_CALL_IO (DRV-01).
 * Nothing is set up until a Pod first uses it, and port_io_stop takes it all down again.
 * Pins are those of UM2411: the Arduino connectors, and STMod+ pins 19 and 20 for CAN. */
#include <string.h>

#include "board.h"
#include "embrin/kgate.h"
#include "embrin/port.h"
#include "memmap.h"
#include "port_stm32.h"

#define TIMEOUT_MS 50U
#define RING 1024U /* a power of two */
#define TIMER_HZ 200000000U
#define CAN_CLOCK_HZ 25000000U /* the crystal */
#define CAN_ELEMENT 4U         /* words of one 8-byte frame in message RAM */
#define CAN_SLOTS 4U

extern I2C_HandleTypeDef hbus_i2c4; /* the touch screen's bus, also on D14/D15 */

enum { UART, I2C, SPI, CAN, PWM, ADC_IN, GPIO, MIC, CHIP, CONTROLS, SDCARD, USB, AUDIO, ETHERNET, COUNT };

static const port_driver_t drivers[COUNT] = {
    [UART] = {"uart8", "PJ8 PJ9", false},            /* D1 transmit, D0 receive */
    [I2C] = {"i2c4", "", false},                     /* D14, D15: owned by the touch driver */
    [SPI] = {"spi5", "PK0 PJ10 PJ11 PK1", false},    /* D13, D11, D12, D10 */
    [CAN] = {"can1", "PB8 PB9", false},              /* needs a CAN transceiver */
    [PWM] = {"pwm", "PF8 PA6 PJ6", false},           /* D3, D5, D9 */
    [ADC_IN] = {"adc", "PA4", false},                /* A0 */
    [GPIO] = {"gpio", "PJ3 PJ4 PJ0 PJ5", false},     /* D2, D4, D7, D8 */
    [MIC] = {"mic", "PE2 PC1", true},
    [CHIP] = {"chip", "", true},
    [CONTROLS] = {"controls", "PK2 PK3 PK4 PK5 PK6 PC13", true},
    [SDCARD] = {"sdcard", "PC8 PC9 PC10 PC11 PC12 PD2", true},
    [USB] = {"usb", "", true},
    [AUDIO] = {"audio", "PE4 PE5 PE6 PG7", true},
    /* RMII to the LAN8742. PC1 is also the microphone's data pin, so the two exclude each other. */
    [ETHERNET] = {"ethernet", "PA1 PA2 PA7 PC1 PC4 PC5 PG11 PG12 PG13", false},
};

static uint32_t enabled, speed[COUNT], loops;
static uint32_t used; /* drivers a Pod has started */

typedef struct {
    volatile uint32_t head, tail;
    uint8_t ring[RING]; /* bytes the serial port has received */
    ADC_HandleTypeDef adc;
} io_memory_t;

_Static_assert(sizeof(io_memory_t) <= IO_RAM_SIZE, "driver memory too small");

#define MEM ((io_memory_t *)IO_RAM_ADDR)

const port_driver_t *port_driver(uint32_t index)
{
    return index < COUNT ? &drivers[index] : NULL;
}

bool port_driver_start(uint32_t index, uint32_t rate, bool loopback)
{
    if (index >= COUNT) {
        return false;
    }
    enabled |= 1U << index;
    speed[index] = rate;
    loops |= loopback ? 1U << index : 0U;
    return true;
}

bool port_sensor_enabled(uint32_t id)
{
    return id <= KG_SENSOR_CONTROLS && (enabled & (1U << (MIC + id))) != 0;
}

bool port_media_enabled(uint32_t media)
{
    return (enabled & (1U << (media == 0 ? SDCARD : USB))) != 0;
}

bool port_net_enabled(void)
{
    return (enabled & (1U << ETHERNET)) != 0;
}

bool port_audio_enabled(void)
{
    return (enabled & (1U << AUDIO)) != 0;
}

static void pins(GPIO_TypeDef *port, uint32_t mask, uint32_t mode, uint32_t alternate)
{
    GPIO_InitTypeDef g = {0};

    g.Pin = mask;
    g.Mode = mode;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_HIGH;
    g.Alternate = alternate;
    HAL_GPIO_Init(port, &g);
}

static bool wait_for(const volatile uint32_t *reg, uint32_t mask, uint32_t value)
{
    const uint32_t start = HAL_GetTick();

    while ((*reg & mask) != value) {
        if (HAL_GetTick() - start > TIMEOUT_MS) {
            return false;
        }
    }
    return true;
}

/* ---- Serial port: UART8, received by interrupt ---- */

void UART8_IRQHandler(void)
{
    UART8->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF;
    while (UART8->ISR & USART_ISR_RXNE_RXFNE) {
        const uint8_t byte = (uint8_t)UART8->RDR;
        if (MEM->head - MEM->tail < RING) {
            MEM->ring[MEM->head % RING] = byte;
            MEM->head++;
        }
    }
}

static void uart_start(void)
{
    const uint32_t baud = speed[UART] != 0 ? speed[UART] : 115200U;

    __HAL_RCC_GPIOJ_CLK_ENABLE();
    __HAL_RCC_UART8_CLK_ENABLE();
    MEM->head = MEM->tail = 0;
    UART8->CR1 = 0;
    UART8->BRR = (HAL_RCC_GetPCLK1Freq() + baud / 2U) / baud;
    /* Loopback: transmit and receive are joined inside the chip (half-duplex mode). */
    UART8->CR3 = (loops & (1U << UART)) ? USART_CR3_HDSEL : 0U;
    pins(GPIOJ, GPIO_PIN_8 | GPIO_PIN_9, GPIO_MODE_AF_PP, GPIO_AF8_UART8);
    UART8->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE | USART_CR1_RXNEIE_RXFNEIE;
    HAL_NVIC_SetPriority(UART8_IRQn, 6, 0);
    HAL_NVIC_EnableIRQ(UART8_IRQn);
}

static int32_t uart_write(const uint8_t *data, uint32_t len)
{
    uint32_t sent = 0;

    for (; sent < len && wait_for(&UART8->ISR, USART_ISR_TXE_TXFNF, USART_ISR_TXE_TXFNF); sent++) {
        UART8->TDR = data[sent];
    }
    return (int32_t)sent;
}

static int32_t uart_read(uint8_t *data, uint32_t room)
{
    uint32_t n = 0;

    for (; n < room && MEM->tail != MEM->head; n++) {
        data[n] = MEM->ring[MEM->tail % RING];
        MEM->tail++;
    }
    return (int32_t)n;
}

/* ---- I2C4: shared with the touch screen, so the chips on the board are out of bounds ---- */

static int32_t i2c_transfer(uint32_t address, const uint8_t *tx, uint32_t tx_len, uint8_t *rx,
                            uint32_t rx_len)
{
    /* Reserved addresses, the audio codec and the touch controllers. */
    if (address < 0x08U || address > 0x77U || address == 0x1AU || address == 0x2AU ||
        address == 0x38U || (tx_len == 0 && rx_len == 0)) {
        return -1;
    }
    const uint16_t at = (uint16_t)(address << 1);
    HAL_StatusTypeDef status = HAL_OK;

    if (rx_len != 0 && (tx_len == 1U || tx_len == 2U)) { /* a register, then a repeated start */
        const uint16_t reg = tx_len == 1U ? tx[0] : (uint16_t)((tx[0] << 8) | tx[1]);
        status = HAL_I2C_Mem_Read(&hbus_i2c4, at, reg,
                                  tx_len == 1U ? I2C_MEMADD_SIZE_8BIT : I2C_MEMADD_SIZE_16BIT, rx,
                                  (uint16_t)rx_len, TIMEOUT_MS);
    } else {
        if (tx_len != 0) {
            status = HAL_I2C_Master_Transmit(&hbus_i2c4, at, (uint8_t *)tx, (uint16_t)tx_len,
                                             TIMEOUT_MS);
        }
        if (status == HAL_OK && rx_len != 0) {
            status = HAL_I2C_Master_Receive(&hbus_i2c4, at, rx, (uint16_t)rx_len, TIMEOUT_MS);
        }
    }
    return status == HAL_OK ? 0 : -1;
}

/* ---- SPI5: master, mode 0, chip select by hand ---- */

static void spi_start(void)
{
    const uint32_t rate = speed[SPI] != 0 ? speed[SPI] : 1000000U;
    uint32_t divider = 0;

    while (divider < 7U && (HAL_RCC_GetPCLK2Freq() >> (divider + 1U)) > rate) {
        divider++;
    }
    __HAL_RCC_GPIOJ_CLK_ENABLE();
    __HAL_RCC_GPIOK_CLK_ENABLE();
    __HAL_RCC_SPI5_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOK, GPIO_PIN_1, GPIO_PIN_SET);
    pins(GPIOK, GPIO_PIN_1, GPIO_MODE_OUTPUT_PP, 0);
    pins(GPIOK, GPIO_PIN_0, GPIO_MODE_AF_PP, GPIO_AF5_SPI5);
    pins(GPIOJ, GPIO_PIN_10 | GPIO_PIN_11, GPIO_MODE_AF_PP, GPIO_AF5_SPI5);
    SPI5->CR1 = SPI_CR1_SSI;
    SPI5->CFG1 = (divider << SPI_CFG1_MBR_Pos) | (7U << SPI_CFG1_DSIZE_Pos);
    SPI5->CFG2 = SPI_CFG2_MASTER | SPI_CFG2_SSM | SPI_CFG2_AFCNTR;
}

static int32_t spi_transfer(const uint8_t *tx, uint8_t *rx, uint32_t len)
{
    bool ok = true;

    if (len == 0) {
        return -1;
    }
    SPI5->CR2 = len;
    SPI5->CR1 |= SPI_CR1_SPE;
    HAL_GPIO_WritePin(GPIOK, GPIO_PIN_1, GPIO_PIN_RESET);
    SPI5->CR1 |= SPI_CR1_CSTART;
    /* One byte at a time, so the receive side never overflows. */
    for (uint32_t i = 0; i < len && ok; i++) {
        ok = wait_for(&SPI5->SR, SPI_SR_TXP, SPI_SR_TXP);
        if (ok) {
            *(volatile uint8_t *)&SPI5->TXDR = tx[i];
            ok = wait_for(&SPI5->SR, SPI_SR_RXP, SPI_SR_RXP);
        }
        if (ok) {
            rx[i] = *(volatile uint8_t *)&SPI5->RXDR;
        }
    }
    ok = ok && wait_for(&SPI5->SR, SPI_SR_EOT, SPI_SR_EOT);
    HAL_GPIO_WritePin(GPIOK, GPIO_PIN_1, GPIO_PIN_SET);
    SPI5->IFCR = SPI_IFCR_EOTC | SPI_IFCR_TXTFC;
    SPI5->CR1 &= ~SPI_CR1_SPE;
    return ok ? 0 : -1;
}

/* ---- CAN: FDCAN1 sending classic frames ---- */

/* Message RAM: the receive FIFO first, then the transmit FIFO. */
#define CAN_RAM ((volatile uint32_t *)SRAMCAN_BASE)
#define CAN_TX_AT (CAN_SLOTS * CAN_ELEMENT)

static bool can_start(void)
{
    const uint32_t rate = speed[CAN] != 0 ? speed[CAN] : 500000U;

    /* 25 time quanta to a bit, sampled at 76 %. */
    if (rate == 0 || CAN_CLOCK_HZ % (rate * 25U) != 0) {
        return false;
    }
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_FDCAN_CLK_ENABLE();
    FDCAN1->CCCR |= FDCAN_CCCR_INIT;
    if (!wait_for(&FDCAN1->CCCR, FDCAN_CCCR_INIT, FDCAN_CCCR_INIT)) {
        return false;
    }
    FDCAN1->CCCR |= FDCAN_CCCR_CCE;
    FDCAN1->NBTP = ((6U - 1U) << FDCAN_NBTP_NSJW_Pos) |
                   ((CAN_CLOCK_HZ / (rate * 25U) - 1U) << FDCAN_NBTP_NBRP_Pos) |
                   ((18U - 1U) << FDCAN_NBTP_NTSEG1_Pos) | ((6U - 1U) << FDCAN_NBTP_NTSEG2_Pos);
    for (uint32_t i = 0; i < 2U * CAN_SLOTS * CAN_ELEMENT; i++) {
        CAN_RAM[i] = 0;
    }
    FDCAN1->RXF0C = CAN_SLOTS << FDCAN_RXF0C_F0S_Pos;
    FDCAN1->TXBC = (CAN_TX_AT << 2) | (CAN_SLOTS << FDCAN_TXBC_TFQS_Pos);
    FDCAN1->RXESC = 0;
    FDCAN1->TXESC = 0;
    if (loops & (1U << CAN)) { /* internal loopback: nothing leaves the chip */
        FDCAN1->CCCR |= FDCAN_CCCR_TEST | FDCAN_CCCR_MON;
        FDCAN1->TEST |= FDCAN_TEST_LBCK;
    } else {
        pins(GPIOB, GPIO_PIN_8 | GPIO_PIN_9, GPIO_MODE_AF_PP, GPIO_AF9_FDCAN1);
    }
    FDCAN1->CCCR &= ~FDCAN_CCCR_INIT;
    return wait_for(&FDCAN1->CCCR, FDCAN_CCCR_INIT, 0);
}

static int32_t can_send(uint32_t id, const uint8_t *data, uint32_t len)
{
    if (id > 0x7FFU || len > 8U || (FDCAN1->TXFQS & FDCAN_TXFQS_TFQF)) {
        return -1;
    }
    const uint32_t slot = (FDCAN1->TXFQS & FDCAN_TXFQS_TFQPI) >> FDCAN_TXFQS_TFQPI_Pos;
    volatile uint32_t *element = CAN_RAM + CAN_TX_AT + slot * CAN_ELEMENT;
    uint32_t word[2] = {0, 0};

    memcpy(word, data, len);
    element[0] = id << 18;
    element[1] = len << 16;
    element[2] = word[0];
    element[3] = word[1];
    __DSB();
    FDCAN1->TXBAR = 1U << slot;
    return 0;
}

static int32_t can_receive(uint8_t *out, uint32_t room)
{
    if ((FDCAN1->RXF0S & FDCAN_RXF0S_F0FL) == 0 || room < 12U) {
        return -1;
    }
    const uint32_t slot = (FDCAN1->RXF0S & FDCAN_RXF0S_F0GI) >> FDCAN_RXF0S_F0GI_Pos;
    const volatile uint32_t *element = CAN_RAM + slot * CAN_ELEMENT;
    const uint32_t id = (element[0] >> 18) & 0x7FFU;
    uint32_t len = (element[1] >> 16) & 0xFU;
    const uint32_t word[2] = {element[2], element[3]};

    len = len > 8U ? 8U : len;
    memcpy(out, &id, 4);
    memcpy(out + 4, word, len);
    FDCAN1->RXF0A = slot;
    return (int32_t)len;
}

/* ---- PWM: TIM13, TIM3 and TIM8, counting microseconds ---- */

static int32_t pwm_set(uint32_t channel, uint32_t hz, uint32_t permille)
{
    static GPIO_TypeDef *const port[3] = {GPIOF, GPIOA, GPIOJ};
    static const uint16_t pin[3] = {GPIO_PIN_8, GPIO_PIN_6, GPIO_PIN_6};
    static const uint8_t alternate[3] = {GPIO_AF9_TIM13, GPIO_AF2_TIM3, GPIO_AF3_TIM8};
    TIM_TypeDef *const timer[3] = {TIM13, TIM3, TIM8};

    if (channel > 2U || permille > 1000U || (hz != 0 && (hz < 16U || hz > 100000U))) {
        return -1;
    }
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOF_CLK_ENABLE();
    __HAL_RCC_GPIOJ_CLK_ENABLE();
    __HAL_RCC_TIM3_CLK_ENABLE();
    __HAL_RCC_TIM8_CLK_ENABLE();
    __HAL_RCC_TIM13_CLK_ENABLE();
    TIM_TypeDef *t = timer[channel];
    if (hz == 0) {
        t->CR1 = 0;
        HAL_GPIO_DeInit(port[channel], pin[channel]);
        return 0;
    }
    const uint32_t period = 1000000U / hz;
    t->PSC = TIMER_HZ / 1000000U - 1U;
    t->ARR = period - 1U;
    if (channel == 2U) { /* TIM8 channel 2 */
        t->CCR2 = period * permille / 1000U;
        t->CCMR1 = (6U << TIM_CCMR1_OC2M_Pos) | TIM_CCMR1_OC2PE;
        t->CCER = TIM_CCER_CC2E;
        t->BDTR = TIM_BDTR_MOE;
    } else {
        t->CCR1 = period * permille / 1000U;
        t->CCMR1 = (6U << TIM_CCMR1_OC1M_Pos) | TIM_CCMR1_OC1PE;
        t->CCER = TIM_CCER_CC1E;
    }
    t->EGR = TIM_EGR_UG;
    t->CR1 = TIM_CR1_CEN;
    pins(port[channel], pin[channel], GPIO_MODE_AF_PP, alternate[channel]);
    return 0;
}

/* ---- Analog input A0: ADC1 channel 18 ---- */

static bool adc_start(void)
{
    ADC_HandleTypeDef *adc = &MEM->adc;

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_ADC12_CLK_ENABLE();
    pins(GPIOA, GPIO_PIN_4, GPIO_MODE_ANALOG, 0);
    memset(adc, 0, sizeof *adc);
    adc->Instance = ADC1;
    adc->Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4;
    adc->Init.Resolution = ADC_RESOLUTION_16B;
    adc->Init.ScanConvMode = ADC_SCAN_DISABLE;
    adc->Init.EOCSelection = ADC_EOC_SINGLE_CONV;
    adc->Init.NbrOfConversion = 1;
    adc->Init.ExternalTrigConv = ADC_SOFTWARE_START;
    adc->Init.ConversionDataManagement = ADC_CONVERSIONDATA_DR;
    adc->Init.Overrun = ADC_OVR_DATA_OVERWRITTEN;
    ADC_ChannelConfTypeDef config = {0};
    config.Channel = ADC_CHANNEL_18;
    config.Rank = ADC_REGULAR_RANK_1;
    config.SamplingTime = ADC_SAMPLETIME_387CYCLES_5;
    config.SingleDiff = ADC_SINGLE_ENDED;
    config.OffsetNumber = ADC_OFFSET_NONE;
    return HAL_ADC_Init(adc) == HAL_OK &&
           HAL_ADCEx_Calibration_Start(adc, ADC_CALIB_OFFSET_LINEARITY, ADC_SINGLE_ENDED) ==
               HAL_OK &&
           HAL_ADC_ConfigChannel(adc, &config) == HAL_OK;
}

static int32_t adc_millivolts(void)
{
    if (HAL_ADC_Start(&MEM->adc) != HAL_OK || HAL_ADC_PollForConversion(&MEM->adc, 10) != HAL_OK) {
        return -1;
    }
    const uint32_t value = HAL_ADC_GetValue(&MEM->adc);
    (void)HAL_ADC_Stop(&MEM->adc);
    return (int32_t)(value * 3300U / 65535U);
}

/* ---- Digital pins D2, D4, D7, D8 ---- */

static const uint16_t gpio_pin[4] = {GPIO_PIN_3, GPIO_PIN_4, GPIO_PIN_0, GPIO_PIN_5};

/* ---- KG_CALL_IO ---- */

/* True if the driver is on; starts it the first time a Pod uses it. */
static bool ready(uint32_t driver)
{
    if (!(enabled & (1U << driver))) {
        return false;
    }
    if (used & (1U << driver)) {
        return true;
    }
    bool ok = true;
    switch (driver) {
    case UART: uart_start(); break;
    case SPI: spi_start(); break;
    case CAN: ok = can_start(); break;
    case ADC_IN: ok = adc_start(); break;
    case GPIO: __HAL_RCC_GPIOJ_CLK_ENABLE(); break;
    default: break;
    }
    if (ok) {
        used |= 1U << driver;
    }
    return ok;
}

int32_t port_io(uint32_t op, uint32_t channel, uint32_t arg, const uint8_t *tx, uint32_t tx_len,
                uint8_t *rx, uint32_t rx_len)
{
    switch (op) {
    case KG_IO_SERIAL_WRITE:
        return tx != NULL && ready(UART) ? uart_write(tx, tx_len) : -1;
    case KG_IO_SERIAL_READ:
        return rx != NULL && ready(UART) ? uart_read(rx, rx_len) : -1;
    case KG_IO_I2C:
        return ready(I2C) ? i2c_transfer(channel, tx, tx_len, rx, rx != NULL ? rx_len : 0U) : -1;
    case KG_IO_SPI:
        return tx != NULL && rx != NULL && tx_len == rx_len && ready(SPI)
                   ? spi_transfer(tx, rx, tx_len) : -1;
    case KG_IO_CAN_SEND:
        return (tx != NULL || tx_len == 0) && ready(CAN) ? can_send(arg, tx, tx_len) : -1;
    case KG_IO_CAN_RECEIVE:
        return rx != NULL && ready(CAN) ? can_receive(rx, rx_len) : -1;
    case KG_IO_PWM:
        return ready(PWM) ? pwm_set(channel, arg, rx_len) : -1;
    case KG_IO_ADC:
        return channel == 0 && ready(ADC_IN) ? adc_millivolts() : -1;
    case KG_IO_GPIO_WRITE:
        if (channel > 3U || !ready(GPIO)) {
            return -1;
        }
        HAL_GPIO_WritePin(GPIOJ, gpio_pin[channel], arg ? GPIO_PIN_SET : GPIO_PIN_RESET);
        pins(GPIOJ, gpio_pin[channel], GPIO_MODE_OUTPUT_PP, 0);
        return 0;
    case KG_IO_GPIO_READ:
        if (channel > 3U || !ready(GPIO)) {
            return -1;
        }
        pins(GPIOJ, gpio_pin[channel], GPIO_MODE_INPUT, 0);
        return HAL_GPIO_ReadPin(GPIOJ, gpio_pin[channel]) == GPIO_PIN_SET;
    default:
        return -1;
    }
}

void port_io_stop(void)
{
    if (used & (1U << UART)) {
        HAL_NVIC_DisableIRQ(UART8_IRQn);
        UART8->CR1 = 0;
        HAL_GPIO_DeInit(GPIOJ, GPIO_PIN_8 | GPIO_PIN_9);
        __HAL_RCC_UART8_CLK_DISABLE();
        memset(MEM->ring, 0, RING); /* nothing received is left for the next Pod */
    }
    if (used & (1U << SPI)) {
        SPI5->CR1 = 0;
        HAL_GPIO_DeInit(GPIOK, GPIO_PIN_0 | GPIO_PIN_1);
        HAL_GPIO_DeInit(GPIOJ, GPIO_PIN_10 | GPIO_PIN_11);
        __HAL_RCC_SPI5_CLK_DISABLE();
    }
    if (used & (1U << CAN)) {
        FDCAN1->CCCR |= FDCAN_CCCR_INIT;
        __HAL_RCC_FDCAN_FORCE_RESET();
        __HAL_RCC_FDCAN_RELEASE_RESET();
        __HAL_RCC_FDCAN_CLK_DISABLE();
        HAL_GPIO_DeInit(GPIOB, GPIO_PIN_8 | GPIO_PIN_9);
    }
    if (used & (1U << PWM)) {
        for (uint32_t i = 0; i < 3U; i++) {
            (void)pwm_set(i, 0, 0);
        }
    }
    if (used & (1U << ADC_IN)) {
        (void)HAL_ADC_DeInit(&MEM->adc);
        __HAL_RCC_ADC12_CLK_DISABLE();
    }
    if (used & (1U << GPIO)) {
        for (uint32_t i = 0; i < 4U; i++) {
            HAL_GPIO_DeInit(GPIOJ, gpio_pin[i]);
        }
    }
    used = 0;
}
