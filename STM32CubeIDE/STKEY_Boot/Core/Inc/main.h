/**
 ******************************************************************************
 * @file    main.h
 * @brief   STKEY UF2 bootloader
 ******************************************************************************
 */

#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C"
{
#endif

#include "stm32g4xx_hal.h"
#include "uf2.h"

#include <stdbool.h>
#include <stdint.h>

#define USER_LED_Pin       GPIO_PIN_12
#define USER_LED_GPIO_Port GPIOB

#define USER_SW_Pin        GPIO_PIN_10
#define USER_SW_GPIO_Port  GPIOB

    typedef enum
    {
        BOOT_ENTRY_NONE = 0,
        BOOT_ENTRY_SWITCH,      /* SW42 held while the board was powered */
        BOOT_ENTRY_APP_INVALID, /* see BootStatus.app_check */
        BOOT_ENTRY_REQUEST,     /* requested by the application (BOOT_REQUEST_MAGIC) */
    } BootEntryReason;

    /* Bootloader status: read it with the debugger (jlink/status.ps1). */
    typedef struct
    {
        uint32_t magic;           /* BOOT_STATUS_MAGIC once UF2 mode has started */
        uint32_t entry_reason;    /* BootEntryReason */
        uint32_t app_check;       /* BootAppCheck at power-on */
        uint32_t page_size;       /* Flash page size (2048 = dual bank, 4096 = single bank) */
        uint32_t usb_init_ok;
        uint32_t usb_mounted;
        uint32_t blocks_written;  /* UF2 blocks programmed */
        uint32_t blocks_expected; /* numBlocks of the UF2 file */
        uint32_t blocks_duplicate;
        uint32_t blocks_rejected; /* wrong family / address range / layout */
        uint32_t flash_errors;    /* erase / program / verify / metadata failures */
        uint32_t image_size;      /* set when the transfer is complete */
        uint32_t image_crc;
        uint32_t complete;        /* 1 = metadata written, 2 = metadata write failed */
    } BootStatus;

#define BOOT_STATUS_MAGIC 0x544F4F42UL /* "BOOT" */

    extern volatile BootStatus g_boot;

    /* Called from the MSC write callback for every sector the host writes. */
    void Boot_NoteUf2Result(Uf2BlockResult result);

    void Error_Handler(void);

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
