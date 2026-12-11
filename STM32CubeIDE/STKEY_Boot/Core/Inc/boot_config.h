/**
 ******************************************************************************
 * @file    boot_config.h
 * @brief   STKEY UF2 bootloader: memory map and USB settings
 *
 * Internal Flash (STM32G474CE, 512KB):
 *
 *   0x0800_0000 - 0x0800_7FFF   32KB   bootloader (this project)
 *   0x0800_8000 - 0x0807_AFFF  460KB   application (written from UF2)
 *   0x0807_B000 - 0x0807_EFFF   16KB   settings (reserved for the application)
 *   0x0807_F000 - 0x0807_FFFF    4KB   boot metadata (CRC32 of the application)
 *
 * Every region starts on a 4KB boundary, so it is page aligned in both the
 * dual-bank (DBANK = 1, 2KB pages) and single-bank (DBANK = 0, 4KB pages)
 * Flash organisations.
 ******************************************************************************
 */

#ifndef BOOT_CONFIG_H
#define BOOT_CONFIG_H

#define BOOT_FLASH_BASE        0x08000000UL
#define BOOT_FLASH_END         0x08080000UL

#define BOOT_APP_BASE          0x08008000UL
#define BOOT_APP_SIZE          0x00073000UL /* 460KB */

#define BOOT_SETTINGS_BASE     0x0807B000UL
#define BOOT_SETTINGS_SIZE     0x00004000UL /* 16KB */

#define BOOT_META_BASE         0x0807F000UL
#define BOOT_META_SIZE         0x00001000UL /* 4KB */

#define BOOT_RAM_BASE          0x20000000UL
#define BOOT_RAM_END           0x20020000UL /* SRAM1 + SRAM2 + CCM SRAM alias */

/* UF2 */
#define BOOT_UF2_FAMILY_ID     0x4C71240AUL /* "STM32G4" in the UF2 family list */
#define BOOT_UF2_PAYLOAD_SIZE  256U
#define BOOT_UF2_MAX_BLOCKS    (BOOT_APP_SIZE / BOOT_UF2_PAYLOAD_SIZE)
#define BOOT_UF2_VOLUME_LABEL  "STKEYBOOT"  /* at most 11 characters */

/* USB */
#define BOOT_USB_VID           0x31BFU /* Yamamoto Works Ltd. */
#define BOOT_USB_PID           0x0006U /* STKEY UF2 bootloader */
#define BOOT_USB_BCD_DEVICE    0x0100U /* bootloader version 1.00 */

/* USER_SW (SW42, PB10, active low, internal pull-up, 100nF across the switch) */
#define BOOT_SW_RELEASE_TIMEOUT_MS 50U

/*
 * UF2 mode requested by the application (configuration HID command 0xFA):
 * the application writes this value to TAMP backup register 0 and resets.
 * Same value as BOOT_REQUEST_MAGIC in STKEY/Core/Src/config_hid.c.
 */
#define BOOT_REQUEST_MAGIC     0x32465542UL /* "BUF2" */

#endif /* BOOT_CONFIG_H */
