/**
 ******************************************************************************
 * @file    uf2.h
 * @brief   STKEY UF2 bootloader: UF2 block handling
 ******************************************************************************
 */

#ifndef UF2_H
#define UF2_H

#include <stdbool.h>
#include <stdint.h>

typedef enum
{
    UF2_BLOCK_NOT_UF2 = 0, /* ordinary file system data: ignored */
    UF2_BLOCK_WRITTEN,
    UF2_BLOCK_DUPLICATE,   /* this block number was already written */
    UF2_BLOCK_REJECTED,    /* UF2 block for another family / address range / layout */
    UF2_BLOCK_FLASH_ERROR,
} Uf2BlockResult;

void Uf2_Init(void);

/* Handle one 512-byte sector written by the host. */
Uf2BlockResult Uf2_WriteSector(uint8_t const* sector);

/* All blocks of the file have been written. */
bool Uf2_IsComplete(void);

/* Bytes from BOOT_APP_BASE up to the end of the highest block written. */
uint32_t Uf2_ImageSize(void);

uint32_t Uf2_BlocksWritten(void);
uint32_t Uf2_BlocksExpected(void);

#endif /* UF2_H */
