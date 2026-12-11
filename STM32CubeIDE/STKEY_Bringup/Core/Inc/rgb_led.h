/**
 ******************************************************************************
 * @file    rgb_led.h
 * @brief   STKEY bring-up: ICLED x8 (Wurth 1312020030000) on PA15 / TIM8_CH1
 ******************************************************************************
 */

#ifndef RGB_LED_H_
#define RGB_LED_H_

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

#define RGB_LED_COUNT 8U

    /* Inspect this structure from the debugger (symbol g_leds). */
    typedef struct
    {
        uint32_t magic;       /* 0x53544B4C ("STKL") once initialised */
        uint32_t init_ok;     /* 1 = TIM8 / DMA started (needs the 170MHz clock) */
        uint32_t frames_sent; /* completed DMA transfers of a full frame */
        uint32_t dma_errors;  /* DMA transfer errors */
        uint32_t busy_skips;  /* frames not started because the previous one was still running */
        uint32_t phase;       /* test pattern step (see rgb_led.c) */
    } RgbLedStatus;

    extern volatile RgbLedStatus g_leds;

    /* Call after SystemClock_Config(): the bit timing assumes TIM8 at 170MHz. */
    bool RgbLed_Init(void);

    /* Call from the main loop: runs the test pattern. */
    void RgbLed_Task(void);

#ifdef __cplusplus
}
#endif

#endif /* RGB_LED_H_ */
