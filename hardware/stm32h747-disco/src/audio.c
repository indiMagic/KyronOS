/* Sound on the headphone jack: SAI1 sends to the WM8994 codec, which is set up over the touch
 * screen's I2C bus. Nothing runs until a Pod starts it. All buffers are in D2 SRAM and are
 * only used while sound runs. */
#include <string.h>

#include "board.h"
#include "embrin/port.h"
#include "memmap.h"
#include "port_stm32.h"
#include "stm32h747i_discovery_bus.h"
#include "wm8994.h"

#define RING 32768U /* stereo frames, 0.68 s; a power of two */
#define HALF 1024U  /* frames the DMA takes at a time, 21 ms */
#define CODEC_ADDRESS 0x34U

typedef struct {
    int16_t dma_buffer[HALF * 2U * 2U]; /* two halves of left and right */
    int16_t ring[RING * 2U];
    SAI_HandleTypeDef sai;
    DMA_HandleTypeDef dma;
    WM8994_Object_t codec;
} audio_memory_t;

_Static_assert(sizeof(audio_memory_t) <= AUDIO_RAM_SIZE, "audio memory too small");

#define MEM ((audio_memory_t *)AUDIO_RAM_ADDR)

static volatile uint32_t head, tail; /* frames queued and frames given to the DMA */
static volatile bool paused;
static bool running;

/* Fills one half of the DMA buffer from the ring, with silence where the ring has nothing. */
static void fill(uint32_t half)
{
    int16_t *to = MEM->dma_buffer + half * HALF * 2U;
    uint32_t ready = paused ? 0U : head - tail;

    if (ready > HALF) {
        ready = HALF;
    }
    for (uint32_t i = 0; i < ready; i++) {
        const uint32_t at = (tail + i) % RING;
        to[2U * i] = MEM->ring[2U * at];
        to[2U * i + 1U] = MEM->ring[2U * at + 1U];
    }
    memset(to + 2U * ready, 0, (HALF - ready) * 4U);
    tail += ready;
    SCB_CleanDCache_by_Addr((uint32_t *)to, HALF * 4U);
}

void DMA2_Stream1_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&MEM->dma);
}

void HAL_SAI_TxHalfCpltCallback(SAI_HandleTypeDef *sai)
{
    if (sai->Instance == SAI1_Block_A) {
        fill(0);
    }
}

void HAL_SAI_TxCpltCallback(SAI_HandleTypeDef *sai)
{
    if (sai->Instance == SAI1_Block_A) {
        fill(1);
    }
}

/* 48 kHz from PLL2, with the same settings as the microphone's clock. */
static bool sai_start(void)
{
    RCC_PeriphCLKInitTypeDef clock = {0};
    GPIO_InitTypeDef gpio = {0};

    clock.PeriphClockSelection = RCC_PERIPHCLK_SAI1;
    clock.Sai1ClockSelection = RCC_SAI1CLKSOURCE_PLL2;
    clock.PLL2.PLL2M = 25;
    clock.PLL2.PLL2N = 344;
    clock.PLL2.PLL2P = 7;
    clock.PLL2.PLL2Q = 1;
    clock.PLL2.PLL2R = 1;
    if (HAL_RCCEx_PeriphCLKConfig(&clock) != HAL_OK) {
        return false;
    }
    __HAL_RCC_SAI1_CLK_ENABLE();
    __HAL_RCC_DMA2_CLK_ENABLE();
    __HAL_RCC_GPIOE_CLK_ENABLE();
    __HAL_RCC_GPIOG_CLK_ENABLE();
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    gpio.Alternate = GPIO_AF6_SAI1;
    gpio.Pin = GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_6; /* frame, bit clock, data */
    HAL_GPIO_Init(GPIOE, &gpio);
    gpio.Pin = GPIO_PIN_7; /* master clock */
    HAL_GPIO_Init(GPIOG, &gpio);

    DMA_HandleTypeDef *dma = &MEM->dma;
    dma->Instance = DMA2_Stream1;
    dma->Init.Request = DMA_REQUEST_SAI1_A;
    dma->Init.Direction = DMA_MEMORY_TO_PERIPH;
    dma->Init.PeriphInc = DMA_PINC_DISABLE;
    dma->Init.MemInc = DMA_MINC_ENABLE;
    dma->Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
    dma->Init.MemDataAlignment = DMA_MDATAALIGN_HALFWORD;
    dma->Init.Mode = DMA_CIRCULAR;
    dma->Init.Priority = DMA_PRIORITY_HIGH;
    if (HAL_DMA_Init(dma) != HAL_OK) {
        return false;
    }

    SAI_HandleTypeDef *sai = &MEM->sai;
    sai->Instance = SAI1_Block_A;
    sai->Init.AudioMode = SAI_MODEMASTER_TX;
    sai->Init.Synchro = SAI_ASYNCHRONOUS;
    sai->Init.SynchroExt = SAI_SYNCEXT_DISABLE;
    sai->Init.OutputDrive = SAI_OUTPUTDRIVE_ENABLE;
    sai->Init.NoDivider = SAI_MASTERDIVIDER_ENABLE;
    sai->Init.FIFOThreshold = SAI_FIFOTHRESHOLD_1QF;
    sai->Init.AudioFrequency = SAI_AUDIO_FREQUENCY_48K;
    sai->Init.MonoStereoMode = SAI_STEREOMODE;
    sai->Init.CompandingMode = SAI_NOCOMPANDING;
    sai->Init.TriState = SAI_OUTPUT_NOTRELEASED;
    sai->Init.Protocol = SAI_FREE_PROTOCOL;
    sai->Init.DataSize = SAI_DATASIZE_16;
    sai->Init.FirstBit = SAI_FIRSTBIT_MSB;
    sai->Init.ClockStrobing = SAI_CLOCKSTROBING_RISINGEDGE;
    sai->FrameInit.FrameLength = 128;
    sai->FrameInit.ActiveFrameLength = 64;
    sai->FrameInit.FSDefinition = SAI_FS_CHANNEL_IDENTIFICATION;
    sai->FrameInit.FSPolarity = SAI_FS_ACTIVE_LOW;
    sai->FrameInit.FSOffset = SAI_FS_BEFOREFIRSTBIT;
    sai->SlotInit.SlotSize = SAI_SLOTSIZE_DATASIZE;
    sai->SlotInit.SlotNumber = 4;
    sai->SlotInit.SlotActive = SAI_SLOTACTIVE_0 | SAI_SLOTACTIVE_2;
    __HAL_LINKDMA(sai, hdmatx, *dma);
    if (HAL_SAI_Init(sai) != HAL_OK) {
        return false;
    }
    __HAL_SAI_ENABLE(sai); /* the codec needs the master clock while it is set up */
    return true;
}

static bool codec_start(void)
{
    WM8994_IO_t bus = {0};
    WM8994_Init_t init = {0};
    uint32_t id = 0;

    bus.Address = CODEC_ADDRESS;
    bus.Init = BSP_I2C4_Init;
    bus.DeInit = BSP_I2C4_DeInit;
    bus.ReadReg = BSP_I2C4_ReadReg16;
    bus.WriteReg = BSP_I2C4_WriteReg16;
    bus.GetTick = BSP_GetTick;
    init.InputDevice = WM8994_IN_NONE;
    init.OutputDevice = WM8994_OUT_HEADPHONE;
    init.Frequency = 48000;
    init.Resolution = WM8994_RESOLUTION_16b;
    init.Volume = 38; /* of 63 */
    return WM8994_RegisterBusIO(&MEM->codec, &bus) == WM8994_OK &&
           WM8994_Reset(&MEM->codec) == WM8994_OK &&
           WM8994_ReadID(&MEM->codec, &id) == WM8994_OK && id == WM8994_ID &&
           WM8994_Init(&MEM->codec, &init) == WM8994_OK && WM8994_Play(&MEM->codec) == WM8994_OK;
}

bool port_audio_start(void)
{
    port_audio_stop();
    if (!port_audio_enabled()) {
        return false;
    }
    __HAL_RCC_D2SRAM1_CLK_ENABLE();
    __HAL_RCC_D2SRAM2_CLK_ENABLE();
    memset(MEM, 0, sizeof *MEM);
    SCB_CleanDCache_by_Addr((uint32_t *)MEM->dma_buffer, sizeof MEM->dma_buffer);
    head = tail = 0;
    paused = false;
    running = true; /* so that a failure below is taken down again */
    HAL_NVIC_SetPriority(DMA2_Stream1_IRQn, 6, 0);
    HAL_NVIC_EnableIRQ(DMA2_Stream1_IRQn);
    if (!sai_start() || !codec_start() ||
        HAL_SAI_Transmit_DMA(&MEM->sai, (uint8_t *)MEM->dma_buffer, HALF * 4U) != HAL_OK) {
        board_log("Audio did not start");
        port_audio_stop();
        return false;
    }
    return true;
}

uint32_t port_audio_write(const int16_t *samples, uint32_t frames)
{
    if (!running) {
        return 0;
    }
    const uint32_t room = RING - (head - tail);
    if (frames > room) {
        frames = room;
    }
    for (uint32_t i = 0; i < frames; i++) {
        const uint32_t at = (head + i) % RING;
        MEM->ring[2U * at] = samples[2U * i];
        MEM->ring[2U * at + 1U] = samples[2U * i + 1U];
    }
    __DMB();
    head += frames;
    return frames;
}

/* What the DMA took last is still on its way out. */
uint32_t port_audio_played(void)
{
    const uint32_t given = tail;

    return running && given > HALF ? given - HALF : 0U;
}

void port_audio_pause(bool on)
{
    paused = on;
}

void port_audio_volume(uint32_t percent)
{
    if (running) {
        (void)WM8994_SetVolume(&MEM->codec, VOLUME_OUTPUT, (uint8_t)(percent * 63U / 100U));
    }
}

void port_audio_stop(void)
{
    if (!running) {
        return;
    }
    running = false;
    (void)WM8994_Stop(&MEM->codec, WM8994_PDWN_SW);
    (void)HAL_SAI_DMAStop(&MEM->sai);
    HAL_NVIC_DisableIRQ(DMA2_Stream1_IRQn);
    (void)HAL_SAI_DeInit(&MEM->sai);
    (void)HAL_DMA_DeInit(&MEM->dma);
}
