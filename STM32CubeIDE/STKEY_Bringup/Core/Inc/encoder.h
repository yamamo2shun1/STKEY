/**
 ******************************************************************************
 * @file    encoder.h
 * @brief   STKEY bring-up: rotary encoders x4 (Bourns PEC11R-4220F-S0024)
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
        int32_t position[ENCODER_COUNT];   /* detents, + = clockwise */
        uint32_t cw[ENCODER_COUNT];        /* clockwise detents */
        uint32_t ccw[ENCODER_COUNT];       /* counter-clockwise detents */
        uint32_t invalid[ENCODER_COUNT];   /* transitions that skipped a state (A and B changed together) */
        uint32_t rest_seen[ENCODER_COUNT]; /* bit n = state n was held for 100ms or more (detent position) */
        uint32_t midi_sent;                /* MIDI messages queued to the host */
        uint32_t midi_dropped;             /* MIDI messages not sent (not mounted or FIFO full) */
    } EncoderStatus;

    extern volatile EncoderStatus g_enc;

    /* Configures the A/B inputs and starts TIM7 sampling (4kHz). */
    bool Encoder_Init(void);

    /* Call from the main loop: reports detents and push switches over RTT and USB MIDI. */
    void Encoder_Task(void);

#ifdef __cplusplus
}
#endif

#endif /* ENCODER_H_ */
