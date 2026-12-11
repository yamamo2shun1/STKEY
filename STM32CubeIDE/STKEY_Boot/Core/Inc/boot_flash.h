/**
 ******************************************************************************
 * @file    boot_flash.h
 * @brief   STKEY UF2 bootloader: internal Flash access and boot metadata
 ******************************************************************************
 */

#ifndef BOOT_FLASH_H
#define BOOT_FLASH_H

#include <stdbool.h>
#include <stdint.h>

/* Boot metadata, stored at BOOT_META_BASE (32 bytes = 4 double words). */
typedef struct
{
    uint32_t magic;      /* BOOT_META_MAGIC */
    uint32_t version;    /* BOOT_META_VERSION */
    uint32_t state;      /* BOOT_META_STATE_* */
    uint32_t app_base;   /* BOOT_APP_BASE */
    uint32_t image_size; /* bytes from BOOT_APP_BASE covered by the CRC (multiple of 4) */
    uint32_t image_crc;  /* CRC peripheral, default setting (CRC-32/MPEG-2 on 32-bit words) */
    uint32_t reserved[2];
} BootMeta;

#define BOOT_META_MAGIC          0x31424B53UL /* "SKB1" */
#define BOOT_META_VERSION        1UL
#define BOOT_META_STATE_UPDATING 0x54445055UL /* "UPDT": a UF2 transfer started and did not finish */
#define BOOT_META_STATE_VALID    0x444C4156UL /* "VALD": image_size / image_crc describe the application */

typedef enum
{
    BOOT_APP_OK = 0,           /* metadata valid and CRC matches */
    BOOT_APP_OK_NO_META,       /* metadata page erased (application written over SWD) */
    BOOT_APP_NO_VECTOR,        /* no plausible vector table at BOOT_APP_BASE */
    BOOT_APP_META_INVALID,     /* metadata is neither erased nor valid */
    BOOT_APP_UPDATE_UNFINISHED,
    BOOT_APP_CRC_MISMATCH,
} BootAppCheck;

/* Flash page size in the current bank organisation (2KB dual bank, 4KB single bank). */
uint32_t BootFlash_PageSize(void);

/* Erase every page that overlaps [addr, addr + size). */
bool BootFlash_Erase(uint32_t addr, uint32_t size);

/* Program and verify. addr and size must be multiples of 8, the area must be erased. */
bool BootFlash_Program(uint32_t addr, uint8_t const* data, uint32_t size);

uint32_t BootFlash_Crc32(uint32_t addr, uint32_t size);

bool BootMeta_Write(uint32_t state, uint32_t image_size, uint32_t image_crc);

BootAppCheck Boot_CheckApplication(void);

#endif /* BOOT_FLASH_H */
