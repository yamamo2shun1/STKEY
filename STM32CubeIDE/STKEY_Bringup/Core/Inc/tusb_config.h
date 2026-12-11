/**
 ******************************************************************************
 * @file    tusb_config.h
 * @brief   TinyUSB configuration (STKEY bring-up: HID keyboard + MIDI)
 ******************************************************************************
 */

#ifndef TUSB_CONFIG_H_
#define TUSB_CONFIG_H_

#ifdef __cplusplus
extern "C"
{
#endif

/*--------------------------------------------------------------------
 * Common
 *--------------------------------------------------------------------*/
#define CFG_TUSB_MCU          OPT_MCU_STM32G4
#define CFG_TUSB_OS           OPT_OS_NONE
#define CFG_TUSB_DEBUG        0

#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN    __attribute__((aligned(4)))

/*--------------------------------------------------------------------
 * Device
 *--------------------------------------------------------------------*/
#define BOARD_TUD_RHPORT       0
#define CFG_TUD_ENABLED        1
#define CFG_TUD_MAX_SPEED      OPT_MODE_FULL_SPEED
#define CFG_TUD_ENDPOINT0_SIZE 64

/* Classes: HID keyboard + MIDI (added together with the encoders) */
#define CFG_TUD_HID            1
#define CFG_TUD_CDC            0
#define CFG_TUD_MSC            0
#define CFG_TUD_MIDI           1
#define CFG_TUD_VENDOR         0

/* Boot keyboard report: modifier + reserved + 6 keycodes */
#define CFG_TUD_HID_EP_BUFSIZE 8

/* MIDI: full-speed bulk endpoints */
#define CFG_TUD_MIDI_EP_BUFSIZE 64
#define CFG_TUD_MIDI_RX_BUFSIZE 64
#define CFG_TUD_MIDI_TX_BUFSIZE 64

#ifdef __cplusplus
}
#endif

#endif /* TUSB_CONFIG_H_ */
