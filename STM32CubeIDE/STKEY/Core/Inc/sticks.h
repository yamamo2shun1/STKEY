/**
 ******************************************************************************
 * @file    sticks.h
 * @brief   STKEY: analog sticks on ADC2 (DMA, circular)
 ******************************************************************************
 */

#ifndef STICKS_H_
#define STICKS_H_

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

    /* Channel order in every array below (= ADC2 regular sequence rank 1..4) */
    typedef enum
    {
        STICK_J1_X = 0, /* J1 pin 2, PB2, ADC2_IN12 */
        STICK_J1_Y,     /* J1 pin 3, PA0, ADC2_IN1 */
        STICK_J2_X,     /* J2 pin 2, PA4, ADC2_IN17 */
        STICK_J2_Y,     /* J2 pin 3, PA5, ADC2_IN13 */
        STICK_CHANNELS
    } StickChannel;

    /* Inspect this structure from the debugger (symbol g_sticks). Values are 12-bit (0..4095). */
    typedef struct
    {
        uint32_t magic;                  /* 0x53544B53 ("STKS") once initialised */
        uint32_t init_ok;                /* 1 = calibration and DMA start succeeded */
        uint32_t dma_cycles;             /* completed sequences of 4 conversions (~1000/s) */
        uint32_t adc_errors;             /* HAL_ADC_ErrorCallback calls (overrun, DMA error) */
        uint32_t raw[STICK_CHANNELS];    /* latest value */
        uint32_t center[STICK_CHANNELS]; /* average at start-up (sticks released), 0 until measured */
        uint32_t center_ok;              /* 1 = center[] has been measured */
    } SticksStatus;

    extern volatile SticksStatus g_sticks;

/* The rest position is measured over the last 64ms before this time after
 * Sticks_Init() (the RGB LEDs fade in and out meanwhile, encoder_midi.c). */
#define STICKS_CENTER_READY_MS 1000U

    /* Call after SystemClock_Config(): the ADC12 kernel clock is SYSCLK. */
    bool Sticks_Init(void);

    /* Call from the main loop: samples the DMA buffer every 1ms. */
    void Sticks_Task(void);

    /* Latest value (0..4095), sampled every 1ms. */
    uint16_t Sticks_GetRaw(StickChannel channel);

    /* Rest position measured at start-up. Valid when Sticks_CenterReady() is true. */
    uint16_t Sticks_GetCenter(StickChannel channel);
    bool Sticks_CenterReady(void);

#ifdef __cplusplus
}
#endif

#endif /* STICKS_H_ */
