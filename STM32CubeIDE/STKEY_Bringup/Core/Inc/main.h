/**
 ******************************************************************************
 * @file    main.h
 * @brief   STKEY bring-up firmware: common definitions
 ******************************************************************************
 */

#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C"
{
#endif

#include "stm32g4xx_hal.h"

#include <stdbool.h>
#include <stdint.h>

/* USER_LED (D43): PB12 -> R29 -> D43 -> GND, active high */
#define USER_LED_Pin       GPIO_PIN_12
#define USER_LED_GPIO_Port GPIOB

/* USER_SW (SW42): PB10 -> switch -> GND (C102 to GND), no external pull-up */
#define USER_SW_Pin        GPIO_PIN_10
#define USER_SW_GPIO_Port  GPIOB

/* HSE: X1 SG-310SCF (24MHz oscillator) -> R26 -> PF0, used in bypass mode */
#define HSE_EXPECTED_HZ    24000000UL
/* HSI16 is +-1% (factory trimmed); allow a margin for the measurement itself */
#define HSE_TOLERANCE_PPM  30000UL

    typedef enum
    {
        BRINGUP_OK = 0,
        BRINGUP_ERR_HSE_NOT_READY,      /* HSERDY did not rise within HSE_STARTUP_TIMEOUT */
        BRINGUP_ERR_HSE_MEASURE_TIMEOUT,/* No HSE/32 edges seen on TIM17 */
        BRINGUP_ERR_HSE_FREQ_OUT_OF_RANGE,
        BRINGUP_ERR_PLL_CONFIG,
        BRINGUP_ERR_CSS_DETECTED,       /* HSE failed while running (clock security system) */
    } BringupError;

    /* Inspect this structure from the debugger (symbol g_bringup). */
    typedef struct
    {
        uint32_t magic;           /* 0x53544B59 ("STKY") once initialised */
        BringupError error;
        uint32_t hse_ready;       /* 1: HSERDY was set in bypass mode */
        uint32_t hse_measured_hz; /* HSE frequency measured against HSI16 */
        uint32_t sysclk_source;   /* RCC_CFGR.SWS: 1=HSI16, 2=HSE, 3=PLL */
        uint32_t sysclk_hz;       /* SystemCoreClock after clock configuration */
        uint32_t css_detected;    /* 1: clock security system fired */
        uint32_t blink_count;     /* incremented on every LED toggle */
        uint32_t usb_init_ok;     /* 1: HSI48/CRS/USB clock configured and tusb_init() succeeded */
        uint32_t usb_mounted;     /* 1: configured by the host */
        uint32_t usb_suspended;   /* 1: bus suspended */
        uint32_t usb_mount_count; /* number of tud_mount_cb() calls */
        uint32_t host_leds;       /* last keyboard LED output report (bit1 = Caps Lock) */
        uint32_t user_sw_presses; /* debounced USER_SW presses */
        uint32_t keys_sent;       /* reports with at least one key down sent to the host */
    } BringupStatus;

    extern volatile BringupStatus g_bringup;

    void Error_Handler(void);

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
