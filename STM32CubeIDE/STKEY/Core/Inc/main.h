/**
 ******************************************************************************
 * @file    main.h
 * @brief   STKEY firmware: common definitions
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

/* Firmware version, BCD (USB bcdDevice): 0x0097 = 0.9.7 */
#define STKEY_FW_BCD       0x0097U

/* HSE: X1 SG-310SCF (24MHz oscillator) -> R26 -> PF0, used in bypass mode */
#define HSE_EXPECTED_HZ    24000000UL
/* HSI16 is +-1% (factory trimmed); allow a margin for the measurement itself */
#define HSE_TOLERANCE_PPM  30000UL

    typedef enum
    {
        STKEY_OK = 0,
        STKEY_ERR_HSE_NOT_READY,      /* HSERDY did not rise within HSE_STARTUP_TIMEOUT */
        STKEY_ERR_HSE_MEASURE_TIMEOUT,/* No HSE/16 edges seen on TIM17 */
        STKEY_ERR_HSE_FREQ_OUT_OF_RANGE,
        STKEY_ERR_PLL_CONFIG,
        STKEY_ERR_CSS_DETECTED,       /* HSE failed while running (clock security system) */
    } StkeyError;

    /* g_stkey.init_ok bits */
#define STKEY_INIT_USB     (1UL << 0) /* HSI48 / CRS / USB clock and tusb_init() */
#define STKEY_INIT_STICKS  (1UL << 1) /* ADC2 + DMA */
#define STKEY_INIT_LEDS    (1UL << 2) /* TIM8 + DMA (needs TIM8 at 170MHz) */
#define STKEY_INIT_ENCODER (1UL << 3) /* TIM7 sampling */

    /* g_stkey.reset_flags bits (RCC_CSR >> 24). A power-on sets BOR and PIN too. */
#define STKEY_RESET_OBL    (1UL << 1) /* option byte load */
#define STKEY_RESET_PIN    (1UL << 2) /* NRST pin (also set by every other reset) */
#define STKEY_RESET_BOR    (1UL << 3) /* power-on or brown-out */
#define STKEY_RESET_SFT    (1UL << 4) /* software (NVIC_SystemReset) */
#define STKEY_RESET_IWDG   (1UL << 5) /* independent watchdog */
#define STKEY_RESET_WWDG   (1UL << 6) /* window watchdog */
#define STKEY_RESET_LPWR   (1UL << 7) /* low-power */

    /* Inspect this structure from the debugger (symbol g_stkey, see jlink/status.ps1). */
    typedef struct
    {
        uint32_t magic;           /* 0x4D4B5453 ("STKM") once initialised */
        uint32_t fw_version;      /* STKEY_FW_BCD */
        StkeyError error;
        uint32_t hse_ready;       /* 1: HSERDY was set in bypass mode */
        uint32_t hse_measured_hz; /* HSE frequency measured against HSI16 */
        uint32_t sysclk_source;   /* RCC_CFGR.SWS: 1=HSI16, 2=HSE, 3=PLL */
        uint32_t sysclk_hz;       /* SystemCoreClock after clock configuration */
        uint32_t css_detected;    /* 1: clock security system fired */
        uint32_t init_ok;         /* STKEY_INIT_* bits: module initialised */
        uint32_t usb_mounted;     /* 1: configured by the host */
        uint32_t usb_suspended;   /* 1: bus suspended */
        uint32_t usb_mount_count; /* number of tud_mount_cb() calls */
        uint32_t host_leds;       /* last keyboard LED output report (bit1 = Caps Lock) */
        uint32_t keys_sent;       /* reports with at least one key down sent to the host */
        uint32_t config_reports;  /* reports received on the configuration HID interface */
        uint32_t config_last_cmd; /* first two bytes of the last one (report[0] << 8 | report[1]) */
        uint32_t keymap_layout;   /* 0 = layout 1, 1 = layout 2 (KC_LAYOUT) */
        uint32_t upper_holders;   /* Upper keys held (upper layer active when > 0) */
        uint32_t stick_dir[2];    /* left / right stick direction (0 - 8, 4 = none, see stick_input.h) */
        uint32_t settings_source; /* 0 = defaults, 1 = loaded from Flash, 2 / 3 = loaded from a version 1 / 2 - 4 record (settings.c) */
        uint32_t settings_seq;    /* sequence number of the last saved record (0 = none) */
        uint32_t settings_saves;  /* records written since reset */
        uint32_t settings_errors; /* failed erase / program / verify */
        uint32_t enc_side;        /* bit n = ENC(n+1) on its right LED / CC (encoder_midi.c) */
        uint32_t cc_value[2];     /* CC values, left / right side: byte n = ENC(n+1) */
        uint32_t midi_sent;       /* Control Change messages sent */
        uint32_t reset_flags;     /* RCC_CSR bits 31..24 at start-up (STKEY_RESET_*), why the MCU last restarted */
        uint32_t boot_count;      /* starts since the backup domain was powered up (TAMP BKP1R), 1 = first since power-on */
    } StkeyStatus;

    extern volatile StkeyStatus g_stkey;

    void Error_Handler(void);

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
