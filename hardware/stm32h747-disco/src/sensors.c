/* Board sensors (DRV-01): MEMS microphone, chip temperature and voltages, joystick and button.
 * Nothing runs until a Pod first asks, and everything is shut down when it ends. All working
 * memory is in D3 SRAM and is only used while a sensor runs. */
#include <string.h>

#include "board.h"
#include "embrin/kgate.h"
#include "embrin/port.h"
#include "memmap.h"
#include "port_stm32.h"

#define PDM_WORDS 8192U /* 64 ms of microphone bits */
#define PDM_PER_SAMPLE 8U /* 8 bits of the first microphone per word, 64 bits per sample */
#define SETTLE 4U         /* filter outputs thrown away before the first sample */

typedef struct {
    uint16_t pdm[PDM_WORDS]; /* written by BDMA, which only reaches D3 SRAM */
    SAI_HandleTypeDef sai;
    DMA_HandleTypeDef dma;
    ADC_HandleTypeDef adc;
} sensor_memory_t;

_Static_assert(sizeof(sensor_memory_t) <= SENSOR_RAM_SIZE, "sensor memory too small");

#define MEM ((sensor_memory_t *)SENSOR_RAM_ADDR)

static uint8_t running; /* bit per KG_SENSOR_ value */

/* Microphone on SAI4: clock on PE2, data on PC1; 1.024 MHz, one-bit samples. */
static bool sound_start(void)
{
    GPIO_InitTypeDef gpio = {0};
    RCC_PeriphCLKInitTypeDef clock = {0};

    clock.PeriphClockSelection = RCC_PERIPHCLK_SAI4A;
    clock.Sai4AClockSelection = RCC_SAI4ACLKSOURCE_PLL2;
    clock.PLL2.PLL2M = 25;
    clock.PLL2.PLL2N = 344;
    clock.PLL2.PLL2P = 7;
    clock.PLL2.PLL2Q = 1;
    clock.PLL2.PLL2R = 1;
    if (HAL_RCCEx_PeriphCLKConfig(&clock) != HAL_OK) {
        return false;
    }
    __HAL_RCC_SAI4_CLK_ENABLE();
    __HAL_RCC_BDMA_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOE_CLK_ENABLE();
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF10_SAI4;
    gpio.Pin = GPIO_PIN_2;
    HAL_GPIO_Init(GPIOE, &gpio);
    gpio.Pull = GPIO_PULLUP;
    gpio.Pin = GPIO_PIN_1;
    HAL_GPIO_Init(GPIOC, &gpio);

    memset(MEM->pdm, 0, sizeof MEM->pdm);
    memset(&MEM->dma, 0, sizeof MEM->dma);
    MEM->dma.Instance = BDMA_Channel0;
    MEM->dma.Init.Request = BDMA_REQUEST_SAI4_A;
    MEM->dma.Init.Direction = DMA_PERIPH_TO_MEMORY;
    MEM->dma.Init.PeriphInc = DMA_PINC_DISABLE;
    MEM->dma.Init.MemInc = DMA_MINC_ENABLE;
    MEM->dma.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
    MEM->dma.Init.MemDataAlignment = DMA_MDATAALIGN_HALFWORD;
    MEM->dma.Init.Mode = DMA_CIRCULAR;
    MEM->dma.Init.Priority = DMA_PRIORITY_HIGH;
    if (HAL_DMA_Init(&MEM->dma) != HAL_OK) {
        return false;
    }

    SAI_HandleTypeDef *sai = &MEM->sai;
    memset(sai, 0, sizeof *sai);
    sai->Instance = SAI4_Block_A;
    sai->Init.AudioFrequency = 128000; /* gives the 1.024 MHz microphone clock */
    sai->Init.MonoStereoMode = SAI_STEREOMODE;
    sai->Init.AudioMode = SAI_MODEMASTER_RX;
    sai->Init.NoDivider = SAI_MASTERDIVIDER_DISABLE;
    sai->Init.Protocol = SAI_FREE_PROTOCOL;
    sai->Init.DataSize = SAI_DATASIZE_16;
    sai->Init.FirstBit = SAI_FIRSTBIT_LSB;
    sai->Init.ClockStrobing = SAI_CLOCKSTROBING_FALLINGEDGE;
    sai->Init.Synchro = SAI_ASYNCHRONOUS;
    sai->Init.OutputDrive = SAI_OUTPUTDRIVE_DISABLE;
    sai->Init.FIFOThreshold = SAI_FIFOTHRESHOLD_1QF;
    sai->Init.SynchroExt = SAI_SYNCEXT_DISABLE;
    sai->Init.CompandingMode = SAI_NOCOMPANDING;
    sai->Init.TriState = SAI_OUTPUT_RELEASED;
    sai->Init.PdmInit.Activation = ENABLE;
    sai->Init.PdmInit.MicPairsNbr = 1;
    sai->Init.PdmInit.ClockEnable = SAI_PDM_CLOCK1_ENABLE;
    sai->FrameInit.FrameLength = 16;
    sai->FrameInit.ActiveFrameLength = 1;
    sai->FrameInit.FSDefinition = SAI_FS_STARTFRAME;
    sai->FrameInit.FSPolarity = SAI_FS_ACTIVE_HIGH;
    sai->FrameInit.FSOffset = SAI_FS_FIRSTBIT;
    sai->SlotInit.SlotSize = SAI_SLOTSIZE_DATASIZE;
    sai->SlotInit.SlotNumber = 1;
    sai->SlotInit.SlotActive = SAI_SLOTACTIVE_0;
    __HAL_LINKDMA(sai, hdmarx, MEM->dma);
    /* The BDMA and SAI interrupts stay off in the NVIC: the buffer is read where it is. */
    return HAL_SAI_Init(sai) == HAL_OK &&
           HAL_SAI_Receive_DMA(sai, (uint8_t *)MEM->pdm, PDM_WORDS) == HAL_OK;
}

/* Turns the latest microphone bits into samples with a third-order CIC filter. */
static void sound_read(kg_sound_t *out)
{
    const uint32_t words = (KG_SOUND_SAMPLES + SETTLE) * PDM_PER_SAMPLE;
    uint32_t written = PDM_WORDS - __HAL_DMA_GET_COUNTER(&MEM->dma);
    uint32_t at = (written + PDM_WORDS - words) % PDM_WORDS;
    uint32_t i1 = 0, i2 = 0, i3 = 0, d1 = 0, d2 = 0, d3 = 0;

    out->rate = 16000;
    for (uint32_t n = 0; n < KG_SOUND_SAMPLES + SETTLE; n++) {
        for (uint32_t w = 0; w < PDM_PER_SAMPLE; w++) {
            uint32_t bits = MEM->pdm[at];
            at = (at + 1U) % PDM_WORDS;
            for (uint32_t b = 0; b < 8U; b++) {
                i1 += ((bits >> b) & 1U) ? 1U : UINT32_MAX;
                i2 += i1;
                i3 += i2;
            }
        }
        uint32_t c1 = i3 - d1, c2 = c1 - d2, c3 = c2 - d3;
        d1 = i3;
        d2 = c1;
        d3 = c2;
        if (n >= SETTLE) {
            int32_t v = (int32_t)c3 / 8; /* full scale is 2^18 */
            out->samples[n - SETTLE] = (int16_t)(v > 32767 ? 32767 : v);
        }
    }
}

static bool chip_start(void)
{
    ADC_HandleTypeDef *adc = &MEM->adc;

    __HAL_RCC_ADC3_CLK_ENABLE();
    memset(adc, 0, sizeof *adc);
    adc->Instance = ADC3;
    adc->Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4;
    adc->Init.Resolution = ADC_RESOLUTION_16B;
    adc->Init.ScanConvMode = ADC_SCAN_DISABLE;
    adc->Init.EOCSelection = ADC_EOC_SINGLE_CONV;
    adc->Init.NbrOfConversion = 1;
    adc->Init.ExternalTrigConv = ADC_SOFTWARE_START;
    adc->Init.ConversionDataManagement = ADC_CONVERSIONDATA_DR;
    adc->Init.Overrun = ADC_OVR_DATA_OVERWRITTEN;
    return HAL_ADC_Init(adc) == HAL_OK &&
           HAL_ADCEx_Calibration_Start(adc, ADC_CALIB_OFFSET_LINEARITY, ADC_SINGLE_ENDED) == HAL_OK;
}

/* One conversion of an internal channel, averaged over four readings. */
static uint32_t convert(uint32_t channel)
{
    ADC_ChannelConfTypeDef config = {0};
    uint32_t sum = 0;

    config.Channel = channel;
    config.Rank = ADC_REGULAR_RANK_1;
    config.SamplingTime = ADC_SAMPLETIME_810CYCLES_5;
    config.SingleDiff = ADC_SINGLE_ENDED;
    config.OffsetNumber = ADC_OFFSET_NONE;
    if (HAL_ADC_ConfigChannel(&MEM->adc, &config) != HAL_OK) {
        return 0;
    }
    for (int i = 0; i < 4; i++) {
        if (HAL_ADC_Start(&MEM->adc) == HAL_OK && HAL_ADC_PollForConversion(&MEM->adc, 10) == HAL_OK) {
            sum += HAL_ADC_GetValue(&MEM->adc);
        }
    }
    (void)HAL_ADC_Stop(&MEM->adc);
    return sum / 4U;
}

/* Uses the factory calibration values: taken at 3.3 V, temperature at two points. */
static void chip_read(kg_chip_t *out)
{
    uint32_t reference = convert(ADC_CHANNEL_VREFINT);
    uint32_t temperature = convert(ADC_CHANNEL_TEMPSENSOR);
    uint32_t battery = convert(ADC_CHANNEL_VBAT); /* a quarter of the battery voltage */
    int32_t cal1 = *TEMPSENSOR_CAL1_ADDR, cal2 = *TEMPSENSOR_CAL2_ADDR;

    out->supply_mv = reference != 0 ? VREFINT_CAL_VREF * *VREFINT_CAL_ADDR / reference : 0U;
    out->battery_mv = battery * out->supply_mv / 65535U * 4U;
    int32_t at_cal_voltage = (int32_t)(temperature * out->supply_mv / TEMPSENSOR_CAL_VREFANALOG);
    out->temperature_mc = (int32_t)((int64_t)(at_cal_voltage - cal1) *
                                    (TEMPSENSOR_CAL2_TEMP - TEMPSENSOR_CAL1_TEMP) * 1000 /
                                    (cal2 - cal1)) + TEMPSENSOR_CAL1_TEMP * 1000;
}

/* Joystick on PK2-PK6 (low when pushed), wake-up button on PC13 (high when pushed). */
static void controls_start(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOK_CLK_ENABLE();
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLUP;
    gpio.Pin = GPIO_PIN_2 | GPIO_PIN_3 | GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_6;
    HAL_GPIO_Init(GPIOK, &gpio);
    gpio.Pull = GPIO_NOPULL;
    gpio.Pin = GPIO_PIN_13;
    HAL_GPIO_Init(GPIOC, &gpio);
}

static void controls_read(kg_controls_t *out)
{
    static const struct { uint16_t pin; uint32_t bit; } joystick[] = {
        {GPIO_PIN_2, KG_CONTROL_SELECT}, {GPIO_PIN_3, KG_CONTROL_DOWN},
        {GPIO_PIN_4, KG_CONTROL_LEFT},   {GPIO_PIN_5, KG_CONTROL_RIGHT},
        {GPIO_PIN_6, KG_CONTROL_UP},
    };

    out->pressed = 0;
    for (unsigned i = 0; i < sizeof joystick / sizeof joystick[0]; i++) {
        if (HAL_GPIO_ReadPin(GPIOK, joystick[i].pin) == GPIO_PIN_RESET) {
            out->pressed |= joystick[i].bit;
        }
    }
    if (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_13) == GPIO_PIN_SET) {
        out->pressed |= KG_CONTROL_BUTTON;
    }
}

bool port_sensor_read(uint32_t id, void *out)
{
    bool first = id < 8U && (running & (1U << id)) == 0;

    if (!port_sensor_enabled(id)) {
        return false;
    }

    switch (id) {
    case KG_SENSOR_SOUND:
        if (first && !sound_start()) {
            return false;
        }
        sound_read(out);
        break;
    case KG_SENSOR_CHIP:
        if (first && !chip_start()) {
            return false;
        }
        chip_read(out);
        break;
    case KG_SENSOR_CONTROLS:
        if (first) {
            controls_start();
        }
        controls_read(out);
        break;
    default:
        return false;
    }
    running |= (uint8_t)(1U << id);
    return true;
}

void port_sensors_stop(void)
{
    if (running & (1U << KG_SENSOR_SOUND)) {
        (void)HAL_SAI_DMAStop(&MEM->sai);
        (void)HAL_SAI_DeInit(&MEM->sai);
        (void)HAL_DMA_DeInit(&MEM->dma);
        __HAL_RCC_SAI4_CLK_DISABLE();
        HAL_GPIO_DeInit(GPIOE, GPIO_PIN_2);
        HAL_GPIO_DeInit(GPIOC, GPIO_PIN_1);
        memset(MEM->pdm, 0, sizeof MEM->pdm); /* no sound is left for the next Pod */
    }
    if (running & (1U << KG_SENSOR_CHIP)) {
        (void)HAL_ADC_DeInit(&MEM->adc);
        __HAL_RCC_ADC3_CLK_DISABLE();
    }
    running = 0;
}
