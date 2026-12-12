/**
 ******************************************************************************
 * @file    sticks.c
 * @brief   STKEY: analog sticks on ADC2 (DMA, circular)
 *
 * Hardware (KiCad STKEY / STKEY-Stick):
 * - J1 / J2 (JST SH 4 pin) to the stick boards (ADA-2765, 10k pots):
 *   pin 1 VCC, pin 2 X wiper, pin 3 Y wiper, pin 4 GND. No RC filter on
 *   the main board.
 * - J1: X = PB2 (ADC2_IN12), Y = PA0 (ADC2_IN1)
 *   J2: X = PA4 (ADC2_IN17), Y = PA5 (ADC2_IN13)
 * - VREF+ = VCC through FB4, so full scale is the 3.3V rail (ratiometric
 *   with the pots).
 *
 * ADC2 setup (same channel order as C4NDY_STK, without its PA1 pot):
 * - Kernel clock SYSCLK (170MHz) / 4 = 42.5MHz, 12-bit.
 * - Continuous scan of 4 channels, 640.5 cycles sampling (10k source),
 *   hardware oversampling x16 >> 4 (12-bit result, less noise).
 *   One sequence takes ~1ms, so the DMA interrupt runs ~2000 times/s.
 * - DMA1 channel 2, circular, half-words into adc_buffer.
 *   adc_buffer is a normal .bss variable in SRAM1. DMA cannot reach CCM
 *   SRAM (the top 32K of the RAM region in the linker script), which is
 *   checked at start-up.
 * - The rest position (center) is the average of the 64 samples that end
 *   STICKS_CENTER_READY_MS (1s) after start-up, so the sticks must not be
 *   touched while the board is being powered (the RGB LEDs fade in and out
 *   during that time).
 *
 * Ported from STKEY_Bringup/Core/Src/sticks.c (verified on the board)
 * without the bring-up min / max tracking and logging.
 ******************************************************************************
 */

#include "sticks.h"

#include "SEGGER_RTT.h"
#include "main.h"

#define STICKS_MAGIC          0x53544B53UL /* "STKS" */

#define CENTER_SAMPLES        64U /* 1 sample per ms */
#define CENTER_SETTLE_MS      (STICKS_CENTER_READY_MS - CENTER_SAMPLES) /* ignore samples before */

/* End of SRAM1 + SRAM2 in the 0x2000_0000 region; CCM SRAM is aliased above it. */
#define DMA_REACHABLE_RAM_END (SRAM2_BASE + SRAM2_SIZE)

volatile SticksStatus g_sticks;

static ADC_HandleTypeDef hadc2;
static DMA_HandleTypeDef hdma_adc2;
static volatile uint16_t adc_buffer[STICK_CHANNELS];

static uint32_t start_ms;
static uint32_t center_sum[STICK_CHANNELS];
static uint32_t center_count;

static bool ADC2_Init(void)
{
    ADC_ChannelConfTypeDef channel = {0};

    hadc2.Instance                         = ADC2;
    hadc2.Init.ClockPrescaler              = ADC_CLOCK_ASYNC_DIV4;
    hadc2.Init.Resolution                  = ADC_RESOLUTION_12B;
    hadc2.Init.DataAlign                   = ADC_DATAALIGN_RIGHT;
    hadc2.Init.GainCompensation            = 0;
    hadc2.Init.ScanConvMode                = ADC_SCAN_ENABLE;
    hadc2.Init.EOCSelection                = ADC_EOC_SEQ_CONV;
    hadc2.Init.LowPowerAutoWait            = DISABLE;
    hadc2.Init.ContinuousConvMode          = ENABLE;
    hadc2.Init.NbrOfConversion             = STICK_CHANNELS;
    hadc2.Init.DiscontinuousConvMode       = DISABLE;
    hadc2.Init.ExternalTrigConv            = ADC_SOFTWARE_START;
    hadc2.Init.ExternalTrigConvEdge        = ADC_EXTERNALTRIGCONVEDGE_NONE;
    hadc2.Init.DMAContinuousRequests       = ENABLE;
    hadc2.Init.Overrun                     = ADC_OVR_DATA_OVERWRITTEN;
    hadc2.Init.OversamplingMode            = ENABLE;
    hadc2.Init.Oversampling.Ratio          = ADC_OVERSAMPLING_RATIO_16;
    hadc2.Init.Oversampling.RightBitShift  = ADC_RIGHTBITSHIFT_4;
    hadc2.Init.Oversampling.TriggeredMode  = ADC_TRIGGEREDMODE_SINGLE_TRIGGER;
    hadc2.Init.Oversampling.OversamplingStopReset = ADC_REGOVERSAMPLING_CONTINUED_MODE;
    if (HAL_ADC_Init(&hadc2) != HAL_OK)
    {
        return false;
    }

    static const uint32_t channels[STICK_CHANNELS] = {ADC_CHANNEL_12, ADC_CHANNEL_1, ADC_CHANNEL_17, ADC_CHANNEL_13};
    static const uint32_t ranks[STICK_CHANNELS]    = {ADC_REGULAR_RANK_1, ADC_REGULAR_RANK_2, ADC_REGULAR_RANK_3, ADC_REGULAR_RANK_4};

    channel.SamplingTime = ADC_SAMPLETIME_640CYCLES_5;
    channel.SingleDiff   = ADC_SINGLE_ENDED;
    channel.OffsetNumber = ADC_OFFSET_NONE;
    channel.Offset       = 0;
    for (uint32_t i = 0; i < STICK_CHANNELS; i++)
    {
        channel.Channel = channels[i];
        channel.Rank    = ranks[i];
        if (HAL_ADC_ConfigChannel(&hadc2, &channel) != HAL_OK)
        {
            return false;
        }
    }
    return true;
}

void HAL_ADC_MspInit(ADC_HandleTypeDef* hadc)
{
    GPIO_InitTypeDef gpio           = {0};
    RCC_PeriphCLKInitTypeDef periph = {0};

    if (hadc->Instance != ADC2)
    {
        return;
    }

    periph.PeriphClockSelection = RCC_PERIPHCLK_ADC12;
    periph.Adc12ClockSelection  = RCC_ADC12CLKSOURCE_SYSCLK;
    if (HAL_RCCEx_PeriphCLKConfig(&periph) != HAL_OK)
    {
        Error_Handler();
    }

    __HAL_RCC_ADC12_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_DMAMUX1_CLK_ENABLE();
    __HAL_RCC_DMA1_CLK_ENABLE();

    gpio.Mode = GPIO_MODE_ANALOG;
    gpio.Pull = GPIO_NOPULL;
    gpio.Pin  = GPIO_PIN_0 | GPIO_PIN_4 | GPIO_PIN_5;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_2;
    HAL_GPIO_Init(GPIOB, &gpio);

    hdma_adc2.Instance                 = DMA1_Channel2;
    hdma_adc2.Init.Request             = DMA_REQUEST_ADC2;
    hdma_adc2.Init.Direction           = DMA_PERIPH_TO_MEMORY;
    hdma_adc2.Init.PeriphInc           = DMA_PINC_DISABLE;
    hdma_adc2.Init.MemInc              = DMA_MINC_ENABLE;
    hdma_adc2.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
    hdma_adc2.Init.MemDataAlignment    = DMA_MDATAALIGN_HALFWORD;
    hdma_adc2.Init.Mode                = DMA_CIRCULAR;
    hdma_adc2.Init.Priority            = DMA_PRIORITY_LOW;
    if (HAL_DMA_Init(&hdma_adc2) != HAL_OK)
    {
        Error_Handler();
    }
    __HAL_LINKDMA(hadc, DMA_Handle, hdma_adc2);

    HAL_NVIC_SetPriority(DMA1_Channel2_IRQn, 8, 0);
    HAL_NVIC_EnableIRQ(DMA1_Channel2_IRQn);
    HAL_NVIC_SetPriority(ADC1_2_IRQn, 8, 0);
    HAL_NVIC_EnableIRQ(ADC1_2_IRQn);
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef* hadc)
{
    if (hadc->Instance == ADC2)
    {
        g_sticks.dma_cycles++;
    }
}

void HAL_ADC_ErrorCallback(ADC_HandleTypeDef* hadc)
{
    if (hadc->Instance == ADC2)
    {
        g_sticks.adc_errors++;
    }
}

void DMA1_Channel2_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_adc2);
}

void ADC1_2_IRQHandler(void)
{
    HAL_ADC_IRQHandler(&hadc2);
}

bool Sticks_Init(void)
{
    g_sticks.magic = STICKS_MAGIC;

    if ((uint32_t) &adc_buffer[STICK_CHANNELS - 1U] >= DMA_REACHABLE_RAM_END)
    {
        SEGGER_RTT_printf(0, "ADC buffer is in CCM SRAM, DMA cannot write it\r\n");
        return false;
    }
    if (!ADC2_Init())
    {
        return false;
    }
    if (HAL_ADCEx_Calibration_Start(&hadc2, ADC_SINGLE_ENDED) != HAL_OK)
    {
        return false;
    }
    if (HAL_ADC_Start_DMA(&hadc2, (uint32_t*) adc_buffer, STICK_CHANNELS) != HAL_OK)
    {
        return false;
    }

    start_ms         = HAL_GetTick();
    g_sticks.init_ok = 1U;
    return true;
}

void Sticks_Task(void)
{
    static uint32_t last_ms = 0U;

    if (g_sticks.init_ok == 0U)
    {
        return;
    }
    uint32_t const now = HAL_GetTick();
    if (now == last_ms)
    {
        return;
    }
    last_ms = now;

    for (uint32_t i = 0; i < STICK_CHANNELS; i++)
    {
        g_sticks.raw[i] = adc_buffer[i];
    }

    if (center_count < CENTER_SAMPLES)
    {
        if ((now - start_ms) < CENTER_SETTLE_MS)
        {
            return;
        }
        for (uint32_t i = 0; i < STICK_CHANNELS; i++)
        {
            center_sum[i] += g_sticks.raw[i];
        }
        if (++center_count == CENTER_SAMPLES)
        {
            for (uint32_t i = 0; i < STICK_CHANNELS; i++)
            {
                g_sticks.center[i] = (center_sum[i] + (CENTER_SAMPLES / 2U)) / CENTER_SAMPLES;
            }
            g_sticks.center_ok = 1U;
            SEGGER_RTT_printf(0, "sticks center: J1 X %u Y %u, J2 X %u Y %u\r\n", (unsigned) g_sticks.center[STICK_J1_X], (unsigned) g_sticks.center[STICK_J1_Y],
                              (unsigned) g_sticks.center[STICK_J2_X], (unsigned) g_sticks.center[STICK_J2_Y]);
        }
    }
}

uint16_t Sticks_GetRaw(StickChannel channel)
{
    return (channel < STICK_CHANNELS) ? (uint16_t) g_sticks.raw[channel] : 0U;
}

uint16_t Sticks_GetCenter(StickChannel channel)
{
    return (channel < STICK_CHANNELS) ? (uint16_t) g_sticks.center[channel] : 0U;
}

bool Sticks_CenterReady(void)
{
    return g_sticks.center_ok != 0U;
}
