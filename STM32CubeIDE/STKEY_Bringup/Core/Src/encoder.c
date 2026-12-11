/**
 ******************************************************************************
 * @file    encoder.c
 * @brief   STKEY bring-up: rotary encoders x4 (Bourns PEC11R-4220F-S0024)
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
 * USB MIDI test output (channel 1):
 * - ENCn rotation: Control Change 15+n (CC16..CC19), value 0..127,
 *   starting at 64, +1 / -1 per detent.
 * - ENCn push switch: Note On / Off, note 59+n (60..63 = C4..D#4).
 ******************************************************************************
 */

#include "encoder.h"

#include "SEGGER_RTT.h"
#include "keyscan.h"
#include "main.h"
#include "usb_hid.h"

#define ENCODER_MAGIC      0x53544B45UL /* "STKE" */

#define SAMPLE_RATE_HZ     4000U
#define STEPS_PER_DETENT   4
#define RESYNC_SAMPLES     (SAMPLE_RATE_HZ / 20U) /* 50ms without a change */
#define REST_HOLD_MS       100U

#define MIDI_CHANNEL       0U   /* channel 1 */
#define MIDI_CC_BASE       16U  /* General Purpose Controller 1..4 */
#define MIDI_NOTE_BASE     60U  /* C4 */
#define MIDI_CC_START      64U
#define MIDI_VELOCITY      100U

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
static volatile int32_t pending[ENCODER_COUNT]; /* detents not yet handled by Encoder_Task */

/* Task state */
static uint32_t task_states;
static uint32_t state_since_ms[ENCODER_COUNT];
static uint8_t midi_value[ENCODER_COUNT];
static uint32_t enc_sw_prev;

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
                pending[n]++;
            }
            else if (steps[n] <= -STEPS_PER_DETENT)
            {
                steps[n] = (int8_t) (steps[n] + STEPS_PER_DETENT);
                pending[n]--;
            }
        }
        else if (idle_samples[n] < RESYNC_SAMPLES)
        {
            if (++idle_samples[n] == RESYNC_SAMPLES)
            {
                /* At rest the sum should be a whole detent (0). */
                if (steps[n] == (STEPS_PER_DETENT - 1))
                {
                    pending[n]++;
                    steps[n] = 0;
                }
                else if (steps[n] == -(STEPS_PER_DETENT - 1))
                {
                    pending[n]--;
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

static void midi_send(uint8_t status, uint8_t data1, uint8_t data2)
{
    if (USB_MidiSend(status, data1, data2))
    {
        g_enc.midi_sent++;
    }
    else
    {
        g_enc.midi_dropped++;
    }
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
    uint32_t const now   = HAL_GetTick();
    for (uint32_t n = 0; n < ENCODER_COUNT; n++)
    {
        stable[n]         = read_state(n, idr_a, idr_b);
        raw_prev[n]       = stable[n];
        midi_value[n]     = MIDI_CC_START;
        state_since_ms[n] = now;
        task_states |= (uint32_t) stable[n] << (2U * n);
    }
    g_enc.states = task_states;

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

void Encoder_Task(void)
{
    static uint32_t last_ms = 0U;

    if (g_enc.init_ok == 0U)
    {
        return;
    }
    uint32_t const now = HAL_GetTick();
    if (now == last_ms)
    {
        return;
    }
    last_ms = now;

    uint32_t const states = g_enc.states;

    for (uint32_t n = 0; n < ENCODER_COUNT; n++)
    {
        /* Detents counted by the ISR */
        __disable_irq();
        int32_t delta = pending[n];
        pending[n]    = 0;
        __enable_irq();

        while (delta != 0)
        {
            int32_t const dir = (delta > 0) ? 1 : -1;
            delta -= dir;

            g_enc.position[n] += dir;
            if (dir > 0)
            {
                g_enc.cw[n]++;
                if (midi_value[n] < 127U)
                {
                    midi_value[n]++;
                }
            }
            else
            {
                g_enc.ccw[n]++;
                if (midi_value[n] > 0U)
                {
                    midi_value[n]--;
                }
            }
            midi_send((uint8_t) (0xB0U | MIDI_CHANNEL), (uint8_t) (MIDI_CC_BASE + n), midi_value[n]);
            SEGGER_RTT_printf(0, "ENC%u %s, position %d, CC%u = %u\r\n", (unsigned) (n + 1U), (dir > 0) ? "CW " : "CCW", (int) g_enc.position[n],
                              (unsigned) (MIDI_CC_BASE + n), (unsigned) midi_value[n]);
        }

        /* Which state the encoder rests in between detents */
        uint32_t const state = (states >> (2U * n)) & 3U;
        if (state != ((task_states >> (2U * n)) & 3U))
        {
            state_since_ms[n] = now;
        }
        else if ((now - state_since_ms[n]) >= REST_HOLD_MS)
        {
            g_enc.rest_seen[n] |= 1UL << state;
        }
    }
    task_states = states;

    /* Push switches (debounced by the key scan) */
    uint32_t const enc_sw  = g_keyscan.enc_sw;
    uint32_t const changed = enc_sw ^ enc_sw_prev;
    for (uint32_t n = 0; n < ENCODER_COUNT; n++)
    {
        if ((changed & (1UL << n)) != 0U)
        {
            bool const down = (enc_sw & (1UL << n)) != 0U;
            midi_send((uint8_t) ((down ? 0x90U : 0x80U) | MIDI_CHANNEL), (uint8_t) (MIDI_NOTE_BASE + n), down ? MIDI_VELOCITY : 0U);
        }
    }
    enc_sw_prev = enc_sw;
}
