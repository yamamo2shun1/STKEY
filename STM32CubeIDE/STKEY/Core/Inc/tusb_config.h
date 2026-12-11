/**
 ******************************************************************************
 * @file    tusb_config.h
 * @brief   TinyUSB configuration (STKEY: HID keyboard + HID configuration + MIDI)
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

/* Classes: HID keyboard, HID configuration (Confiseur protocol), MIDI */
#define CFG_TUD_HID            2
#define CFG_TUD_CDC            0
#define CFG_TUD_MSC            0
#define CFG_TUD_MIDI           1
#define CFG_TUD_VENDOR         0

/* Largest HID report: the 32-byte configuration report (keyboard reports are 8 bytes) */
#define CFG_TUD_HID_EP_BUFSIZE 32

/* MIDI: full-speed bulk endpoints */
#define CFG_TUD_MIDI_EP_BUFSIZE 64
#define CFG_TUD_MIDI_RX_BUFSIZE 64
#define CFG_TUD_MIDI_TX_BUFSIZE 64

#ifdef __cplusplus
}
#endif

#endif /* TUSB_CONFIG_H_ */
