/**
 ******************************************************************************
 * @file    encoder.h
 * @brief   STKEY: rotary encoders x4 (Bourns PEC11R-4220F-S0024)
 ******************************************************************************
 */

#ifndef ENCODER_H_
#define ENCODER_H_

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

#define ENCODER_COUNT 4U

    /* Inspect this structure from the debugger (symbol g_enc). Arrays are ENC1..ENC4. */
    typedef struct
    {
        uint32_t magic;                    /* 0x53544B45 ("STKE") once initialised */
        uint32_t init_ok;                  /* 1 = TIM7 sampling started */
        uint32_t sample_count;             /* TIM7 samples (4000/s) */
        uint32_t states;                   /* current A/B states, 2 bits per encoder (bit1 = A, bit0 = B) */
        int32_t position[ENCODER_COUNT];   /* detents since start-up, + = clockwise */
        uint32_t invalid[ENCODER_COUNT];   /* transitions that skipped a state (A and B changed together) */
    } EncoderStatus;

    extern volatile EncoderStatus g_enc;

    /* Configures the A/B inputs and starts TIM7 sampling (4kHz). */
    bool Encoder_Init(void);

    /* Detents turned since the previous call (+ = clockwise), for encoder index 0..3 = ENC1..4. */
    int32_t Encoder_TakeDetents(uint32_t index);

#ifdef __cplusplus
}
#endif

#endif /* ENCODER_H_ */
