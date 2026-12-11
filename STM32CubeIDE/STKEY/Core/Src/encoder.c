/**
 ******************************************************************************
 * @file    encoder.c
 * @brief   STKEY: rotary encoders x4 (Bourns PEC11R-4220F-S0024)
 *
 * Hardware (KiCad STKEY, ENCODER sheet):
 * - 24 detents / 24 pulses per turn: one full A/B cycle per detent.
 * - A / B have 10k pull-ups, common C to GND (low = contact closed).
 *   No RC filter. The push switches are read by the key scan (U3).
 *     ENC1: A = PB3, B = PB4    ENC2: A = PB5, B = PB6
 *     ENC3: A = PA8, B = PA9    ENC4: A = PB0, B = PB1
 * - PB3 / PB4 are JTDO / NJTRST after reset; only SWD is used, so they are
 *   switched to plain inputs.
 *
 * Decoding:
 * - TIM7 interrupt samples all inputs every 250us (4kHz).
 * - A new A/B state is accepted after 2 identical samples (glitch filter).
 * - Quadrature table: each valid step adds +1 / -1, a jump of both bits
 *   is counted as invalid. State = (A << 1) | B; clockwise is taken as
 *   A leading B: 3 -> 1 -> 0 -> 2 -> 3 (confirmed on the board).
 * - One detent = 4 steps. The state the encoder rests in at a detent is
 *   not fixed: on this board ENC1 rested in 3, ENC2..4 in 2 or 3 and ENC3
 *   also in 1 (an A or B edge lies close to the detent). So detents are
 *   counted from the step sum, not from a fixed rest state. Bounce back
 *   and forth cancels.
 * - After 50ms without a change the sum is resynchronised: a remainder of
 *   3 steps counts as one detent (stopped just short of the edge next to
 *   the detent), 1 step is dropped (stopped just past it). A remainder of
 *   2 is half a detent, e.g. the knob held half way: it is kept, otherwise
 *   pausing mid-click would count the same detent twice.
 *
 * Ported from STKEY_Bringup/Core/Src/encoder.c (verified on the board)
 * without the bring-up MIDI test output and rest-state tracking. What a
 * detent does is decided by the caller of Encoder_TakeDetents().
 ******************************************************************************
 */

#include "encoder.h"

#include "main.h"

#define ENCODER_MAGIC      0x53544B45UL /* "STKE" */

#define SAMPLE_RATE_HZ     4000U
#define STEPS_PER_DETENT   4
#define RESYNC_SAMPLES     (SAMPLE_RATE_HZ / 20U) /* 50ms without a change */

typedef struct
{
    GPIO_TypeDef* a_port;
    uint16_t a_pin;
    GPIO_TypeDef* b_port;
    uint16_t b_pin;
} EncoderPins;

static const EncoderPins pins[ENCODER_COUNT] = {
    {GPIOB, GPIO_PIN_3, GPIOB, GPIO_PIN_4},
    {GPIOB, GPIO_PIN_5, GPIOB, GPIO_PIN_6},
    {GPIOA, GPIO_PIN_8, GPIOA, GPIO_PIN_9},
    {GPIOB, GPIO_PIN_0, GPIOB, GPIO_PIN_1},
};

/* Index: (previous state << 2) | new state */
static const int8_t quadrature[16] = {
    0, -1, +1, 0, /* from 0 */
    +1, 0, 0, -1, /* from 1 */
    -1, 0, 0, +1, /* from 2 */
    0, +1, -1, 0, /* from 3 */
};

volatile EncoderStatus g_enc;

/* ISR state */
static uint8_t raw_prev[ENCODER_COUNT];
static uint8_t stable[ENCODER_COUNT];
static int8_t steps[ENCODER_COUNT];
static uint16_t idle_samples[ENCODER_COUNT];
static volatile int32_t pending[ENCODER_COUNT]; /* detents not yet taken by Encoder_TakeDetents */

/* Called from the ISR for every detent. */
static void add_detent(uint32_t n, int32_t dir)
{
    pending[n] += dir;
    g_enc.position[n] += dir;
}

static uint8_t read_state(uint32_t n, uint32_t idr_a, uint32_t idr_b)
{
    uint32_t const a = ((pins[n].a_port == GPIOA) ? idr_a : idr_b) & pins[n].a_pin;
    uint32_t const b = ((pins[n].b_port == GPIOA) ? idr_a : idr_b) & pins[n].b_pin;
    return (uint8_t) (((a != 0U) ? 2U : 0U) | ((b != 0U) ? 1U : 0U));
}

void TIM7_DAC_IRQHandler(void)
{
    if ((TIM7->SR & TIM_SR_UIF) == 0U)
    {
        return;
    }
    TIM7->SR = ~TIM_SR_UIF;

    uint32_t const idr_a = GPIOA->IDR;
    uint32_t const idr_b = GPIOB->IDR;
    uint32_t states      = 0U;

    for (uint32_t n = 0; n < ENCODER_COUNT; n++)
    {
        uint8_t const raw = read_state(n, idr_a, idr_b);
        uint8_t const old = stable[n];

        if ((raw == raw_prev[n]) && (raw != old))
        {
            stable[n]       = raw;
            idle_samples[n] = 0U;
            if ((raw ^ old) == 3U)
            {
                g_enc.invalid[n]++;
            }
            else
            {
                steps[n] = (int8_t) (steps[n] + quadrature[(old << 2) | raw]);
            }

            if (steps[n] >= STEPS_PER_DETENT)
            {
                steps[n] = (int8_t) (steps[n] - STEPS_PER_DETENT);
                add_detent(n, 1);
            }
            else if (steps[n] <= -STEPS_PER_DETENT)
            {
                steps[n] = (int8_t) (steps[n] + STEPS_PER_DETENT);
                add_detent(n, -1);
            }
        }
        else if (idle_samples[n] < RESYNC_SAMPLES)
        {
            if (++idle_samples[n] == RESYNC_SAMPLES)
            {
                /* At rest the sum should be a whole detent (0). */
                if (steps[n] == (STEPS_PER_DETENT - 1))
                {
                    add_detent(n, 1);
                    steps[n] = 0;
                }
                else if (steps[n] == -(STEPS_PER_DETENT - 1))
                {
                    add_detent(n, -1);
                    steps[n] = 0;
                }
                else if ((steps[n] == 1) || (steps[n] == -1))
                {
                    steps[n] = 0;
                }
            }
        }
        raw_prev[n] = raw;
        states |= (uint32_t) stable[n] << (2U * n);
    }

    g_enc.states = states;
    g_enc.sample_count++;
}

bool Encoder_Init(void)
{
    GPIO_InitTypeDef gpio = {0};

    g_enc.magic = ENCODER_MAGIC;

    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();

    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_NOPULL; /* 10k pull-ups on the board */
    gpio.Pin  = GPIO_PIN_8 | GPIO_PIN_9;
    HAL_GPIO_Init(GPIOA, &gpio);
    gpio.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_3 | GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_6;
    HAL_GPIO_Init(GPIOB, &gpio);

    uint32_t const idr_a = GPIOA->IDR;
    uint32_t const idr_b = GPIOB->IDR;
    uint32_t states      = 0U;
    for (uint32_t n = 0; n < ENCODER_COUNT; n++)
    {
        stable[n]   = read_state(n, idr_a, idr_b);
        raw_prev[n] = stable[n];
        states |= (uint32_t) stable[n] << (2U * n);
    }
    g_enc.states = states;

    /* TIM7: 1MHz count, update at 4kHz */
    uint32_t const pclk1   = HAL_RCC_GetPCLK1Freq();
    uint32_t const tim_clk = ((RCC->CFGR & RCC_CFGR_PPRE1) == RCC_HCLK_DIV1) ? pclk1 : (2U * pclk1);

    __HAL_RCC_TIM7_CLK_ENABLE();
    TIM7->CR1  = 0U;
    TIM7->PSC  = (tim_clk / 1000000U) - 1U;
    TIM7->ARR  = (1000000U / SAMPLE_RATE_HZ) - 1U;
    TIM7->EGR  = TIM_EGR_UG;
    TIM7->SR   = 0U;
    TIM7->DIER = TIM_DIER_UIE;
    HAL_NVIC_SetPriority(TIM7_DAC_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(TIM7_DAC_IRQn);
    TIM7->CR1 = TIM_CR1_CEN;

    g_enc.init_ok = 1U;
    return true;
}

int32_t Encoder_TakeDetents(uint32_t index)
{
    if (index >= ENCODER_COUNT)
    {
        return 0;
    }

    uint32_t const primask = __get_PRIMASK();
    __disable_irq();
    int32_t const delta = pending[index];
    pending[index]      = 0;
    __set_PRIMASK(primask);

    return delta;
}
