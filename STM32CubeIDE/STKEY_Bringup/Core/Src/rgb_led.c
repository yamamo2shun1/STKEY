/**
 ******************************************************************************
 * @file    rgb_led.c
 * @brief   STKEY bring-up: ICLED x8 (Wurth 1312020030000) on PA15 / TIM8_CH1
 *
 * Hardware (KiCad STKEY, ENCODER sheet):
 * - RGB_LED (PA15) -> ICLED1 DIN, DOUT -> next DIN ... ICLED8 (DOUT open).
 * - Powered from VCC (3.3V), 100nF per LED.
 * - On the board ICLED1..4 sit in a row below ENC1 / ENC2 (left to right)
 *   and ICLED5..8 below ENC3 / ENC4.
 *
 * Signal (same part and timing as C4NDY_STK):
 * - 24 bits per LED, G R B, MSB first.
 * - TIM8 170MHz / 12 = 14.17MHz, period 15 ticks = 1.06us per bit,
 *   "1" = 12 ticks high (0.85us), "0" = 4 ticks high (0.28us).
 * - TIM8 runs PWM all the time with CCR1 = 0, so PA15 is driven low
 *   between frames (reset / latch).
 * - A frame is sent by DMA1 channel 3 on the TIM8 update request, writing
 *   the next compare value into the CCR1 preload: each value is written a
 *   full bit period before it becomes active. The last entry is 0 so the
 *   line stays low after the frame.
 ******************************************************************************
 */

#include "rgb_led.h"

#include "SEGGER_RTT.h"
#include "main.h"

#include <string.h>

#define RGB_LED_MAGIC      0x53544B4CUL /* "STKL" */

#define TIM8_CLOCK_HZ      170000000UL
#define TIM8_PRESCALER     (12U - 1U)
#define TIM8_PERIOD        (15U - 1U)
#define BIT_ONE            12U
#define BIT_ZERO           4U

#define BITS_PER_LED       24U
#define FRAME_WORDS        (RGB_LED_COUNT * BITS_PER_LED + 1U)

#define TEST_LEVEL         0x20U /* 1/8 brightness for the test */
#define FRAME_INTERVAL_MS  20U   /* > 280us reset time between frames */

typedef struct
{
    uint8_t r;
    uint8_t g;
    uint8_t b;
} Rgb;

/* Test pattern: all red, green, blue, white (1s each), then LED1..8 one by one in white (0.5s each). */
typedef struct
{
    Rgb color;
    int8_t only;  /* -1 = all LEDs, otherwise index of the single lit LED */
    uint16_t ms;
    const char* name;
} PatternStep;

static const PatternStep pattern[] = {
    {{TEST_LEVEL, 0, 0}, -1, 1000U, "all red"},
    {{0, TEST_LEVEL, 0}, -1, 1000U, "all green"},
    {{0, 0, TEST_LEVEL}, -1, 1000U, "all blue"},
    {{TEST_LEVEL, TEST_LEVEL, TEST_LEVEL}, -1, 1000U, "all white"},
    {{TEST_LEVEL, TEST_LEVEL, TEST_LEVEL}, 0, 500U, "ICLED1"},
    {{TEST_LEVEL, TEST_LEVEL, TEST_LEVEL}, 1, 500U, "ICLED2"},
    {{TEST_LEVEL, TEST_LEVEL, TEST_LEVEL}, 2, 500U, "ICLED3"},
    {{TEST_LEVEL, TEST_LEVEL, TEST_LEVEL}, 3, 500U, "ICLED4"},
    {{TEST_LEVEL, TEST_LEVEL, TEST_LEVEL}, 4, 500U, "ICLED5"},
    {{TEST_LEVEL, TEST_LEVEL, TEST_LEVEL}, 5, 500U, "ICLED6"},
    {{TEST_LEVEL, TEST_LEVEL, TEST_LEVEL}, 6, 500U, "ICLED7"},
    {{TEST_LEVEL, TEST_LEVEL, TEST_LEVEL}, 7, 500U, "ICLED8"},
};
#define PATTERN_STEPS (sizeof(pattern) / sizeof(pattern[0]))

volatile RgbLedStatus g_leds;

static TIM_HandleTypeDef htim8;
static DMA_HandleTypeDef hdma_tim8_up;
static uint32_t frame[FRAME_WORDS]; /* .bss in SRAM1 (DMA cannot reach CCM SRAM) */
static volatile bool frame_busy;

static uint32_t step_started_ms;
static uint32_t last_frame_ms;

static void frame_done(DMA_HandleTypeDef* hdma)
{
    (void) hdma;
    __HAL_TIM_DISABLE_DMA(&htim8, TIM_DMA_UPDATE);
    g_leds.frames_sent++;
    frame_busy = false;
}

static void frame_error(DMA_HandleTypeDef* hdma)
{
    (void) hdma;
    __HAL_TIM_DISABLE_DMA(&htim8, TIM_DMA_UPDATE);
    g_leds.dma_errors++;
    frame_busy = false;
}

void DMA1_Channel3_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_tim8_up);
}

static void encode_byte(uint32_t* out, uint8_t value)
{
    for (uint32_t bit = 0; bit < 8U; bit++)
    {
        out[bit] = ((value & (0x80U >> bit)) != 0U) ? BIT_ONE : BIT_ZERO;
    }
}

static bool send_frame(const Rgb colors[RGB_LED_COUNT])
{
    if (frame_busy)
    {
        g_leds.busy_skips++;
        return false;
    }

    for (uint32_t i = 0; i < RGB_LED_COUNT; i++)
    {
        uint32_t* const led = &frame[i * BITS_PER_LED];
        encode_byte(&led[0], colors[i].g);
        encode_byte(&led[8], colors[i].r);
        encode_byte(&led[16], colors[i].b);
    }
    frame[FRAME_WORDS - 1U] = 0U;

    frame_busy                     = true;
    hdma_tim8_up.XferCpltCallback  = frame_done;
    hdma_tim8_up.XferErrorCallback = frame_error;
    if (HAL_DMA_Start_IT(&hdma_tim8_up, (uint32_t) frame, (uint32_t) &TIM8->CCR1, FRAME_WORDS) != HAL_OK)
    {
        frame_busy = false;
        g_leds.dma_errors++;
        return false;
    }
    /* Only transfer complete / error are needed. */
    __HAL_DMA_DISABLE_IT(&hdma_tim8_up, DMA_IT_HT);
    __HAL_TIM_ENABLE_DMA(&htim8, TIM_DMA_UPDATE);
    return true;
}

bool RgbLed_Init(void)
{
    GPIO_InitTypeDef gpio      = {0};
    TIM_OC_InitTypeDef oc      = {0};
    uint32_t const tim_clock_hz = HAL_RCC_GetPCLK2Freq() * (((RCC->CFGR & RCC_CFGR_PPRE2) == RCC_HCLK_DIV1) ? 1U : 2U);

    g_leds.magic = RGB_LED_MAGIC;

    if (tim_clock_hz != TIM8_CLOCK_HZ)
    {
        SEGGER_RTT_printf(0, "RGB LED: TIM8 clock %u Hz, needs %u Hz\r\n", (unsigned) tim_clock_hz, (unsigned) TIM8_CLOCK_HZ);
        return false;
    }

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_TIM8_CLK_ENABLE();
    __HAL_RCC_DMAMUX1_CLK_ENABLE();
    __HAL_RCC_DMA1_CLK_ENABLE();

    htim8.Instance               = TIM8;
    htim8.Init.Prescaler         = TIM8_PRESCALER;
    htim8.Init.CounterMode       = TIM_COUNTERMODE_UP;
    htim8.Init.Period            = TIM8_PERIOD;
    htim8.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    htim8.Init.RepetitionCounter = 0;
    htim8.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_PWM_Init(&htim8) != HAL_OK)
    {
        return false;
    }

    oc.OCMode       = TIM_OCMODE_PWM1; /* high while CNT < CCR1 */
    oc.Pulse        = 0U;
    oc.OCPolarity   = TIM_OCPOLARITY_HIGH;
    oc.OCNPolarity  = TIM_OCNPOLARITY_HIGH;
    oc.OCFastMode   = TIM_OCFAST_DISABLE;
    oc.OCIdleState  = TIM_OCIDLESTATE_RESET;
    oc.OCNIdleState = TIM_OCNIDLESTATE_RESET;
    if (HAL_TIM_PWM_ConfigChannel(&htim8, &oc, TIM_CHANNEL_1) != HAL_OK) /* also sets the CCR1 preload */
    {
        return false;
    }

    hdma_tim8_up.Instance                 = DMA1_Channel3;
    hdma_tim8_up.Init.Request             = DMA_REQUEST_TIM8_UP;
    hdma_tim8_up.Init.Direction           = DMA_MEMORY_TO_PERIPH;
    hdma_tim8_up.Init.PeriphInc           = DMA_PINC_DISABLE;
    hdma_tim8_up.Init.MemInc              = DMA_MINC_ENABLE;
    hdma_tim8_up.Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD;
    hdma_tim8_up.Init.MemDataAlignment    = DMA_MDATAALIGN_WORD;
    hdma_tim8_up.Init.Mode                = DMA_NORMAL;
    hdma_tim8_up.Init.Priority            = DMA_PRIORITY_VERY_HIGH;
    if (HAL_DMA_Init(&hdma_tim8_up) != HAL_OK)
    {
        return false;
    }
    HAL_NVIC_SetPriority(DMA1_Channel3_IRQn, 8, 0);
    HAL_NVIC_EnableIRQ(DMA1_Channel3_IRQn);

    /* PA15 is JTDI after reset (pull-up); only SWD is used, so it is free. */
    gpio.Pin       = GPIO_PIN_15;
    gpio.Mode      = GPIO_MODE_AF_PP;
    gpio.Pull      = GPIO_NOPULL;
    gpio.Speed     = GPIO_SPEED_FREQ_LOW;
    gpio.Alternate = GPIO_AF2_TIM8;
    HAL_GPIO_Init(GPIOA, &gpio);

    /* Free-running PWM with CCR1 = 0: PA15 stays low until a frame is sent. */
    if (HAL_TIM_PWM_Start(&htim8, TIM_CHANNEL_1) != HAL_OK)
    {
        return false;
    }

    step_started_ms = HAL_GetTick();
    last_frame_ms   = step_started_ms - FRAME_INTERVAL_MS;
    g_leds.phase    = 0U;
    g_leds.init_ok  = 1U;
    SEGGER_RTT_printf(0, "RGB LED: %s\r\n", pattern[0].name);
    return true;
}

void RgbLed_Task(void)
{
    if (g_leds.init_ok == 0U)
    {
        return;
    }

    uint32_t const now = HAL_GetTick();
    if ((now - step_started_ms) >= pattern[g_leds.phase].ms)
    {
        step_started_ms = now;
        g_leds.phase    = (g_leds.phase + 1U) % PATTERN_STEPS;
        SEGGER_RTT_printf(0, "RGB LED: %s\r\n", pattern[g_leds.phase].name);
    }

    /* Resend the current step regularly, so a missed frame is corrected. */
    if ((now - last_frame_ms) < FRAME_INTERVAL_MS)
    {
        return;
    }
    last_frame_ms = now;

    PatternStep const* const step = &pattern[g_leds.phase];
    Rgb colors[RGB_LED_COUNT];
    memset(colors, 0, sizeof(colors));
    for (uint32_t i = 0; i < RGB_LED_COUNT; i++)
    {
        if ((step->only < 0) || ((uint32_t) step->only == i))
        {
            colors[i] = step->color;
        }
    }
    (void) send_frame(colors);
}
