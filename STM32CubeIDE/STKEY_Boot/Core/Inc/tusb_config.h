/**
 ******************************************************************************
 * @file    tusb_config.h
 * @brief   TinyUSB configuration (STKEY UF2 bootloader: mass storage only)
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

/* Classes: mass storage (virtual FAT16 disk for UF2 files) */
#define CFG_TUD_HID            0
#define CFG_TUD_CDC            0
#define CFG_TUD_MSC            1
#define CFG_TUD_MIDI           0
#define CFG_TUD_VENDOR         0

/* One sector per write callback (see uf2_disk.c) */
#define CFG_TUD_MSC_EP_BUFSIZE 512

#ifdef __cplusplus
}
#endif

#endif /* TUSB_CONFIG_H_ */
