/**
 ******************************************************************************
 * @file    uf2.c
 * @brief   STKEY UF2 bootloader: UF2 block handling
 *
 * Accepted blocks (anything else that looks like UF2 is rejected):
 * - family ID flag set, family = STM32G4 (BOOT_UF2_FAMILY_ID)
 * - one contiguous image starting at BOOT_APP_BASE: block n carries the
 *   256 bytes at BOOT_APP_BASE + n * 256, and numBlocks * 256 fits in the
 *   application region (bin2uf2.py and "uf2conv.py -b" from a .bin produce
 *   this layout)
 * - the same numBlocks in every block of the file
 *
 * Checking the address against the block number rejects every block of a
 * file built for another address, whatever order the blocks arrive in, so
 * such a file never touches the application.
 *
 * - Before the first block is programmed the metadata is set to "updating",
 *   so an interrupted transfer keeps the device in the bootloader.
 * - A Flash page is erased the first time a block falls into it.
 * - Block numbers are tracked, so blocks the host sends again are skipped.
 ******************************************************************************
 */

#include "uf2.h"

#include "boot_config.h"
#include "boot_flash.h"

#include <string.h>

#define UF2_MAGIC_START0 0x0A324655UL /* "UF2\n" */
#define UF2_MAGIC_START1 0x9E5D5157UL
#define UF2_MAGIC_END    0x0AB16F30UL

#define UF2_FLAG_NOT_MAIN_FLASH 0x00000001UL
#define UF2_FLAG_FILE_CONTAINER 0x00001000UL
#define UF2_FLAG_FAMILY_ID      0x00002000UL

#define ERASE_UNIT_SIZE  0x800U /* smallest page size (dual bank) */
#define ERASE_UNIT_COUNT (BOOT_APP_SIZE / ERASE_UNIT_SIZE)

typedef struct
{
    uint32_t magic_start0;
    uint32_t magic_start1;
    uint32_t flags;
    uint32_t target_addr;
    uint32_t payload_size;
    uint32_t block_no;
    uint32_t num_blocks;
    uint32_t family_id; /* file size when UF2_FLAG_FAMILY_ID is not set */
    uint8_t data[476];
    uint32_t magic_end;
} Uf2Block;

_Static_assert(sizeof(Uf2Block) == 512U, "UF2 block must be 512 bytes");
_Static_assert((BOOT_APP_BASE % 0x1000U) == 0U, "application must start on a 4KB page");
_Static_assert((BOOT_APP_SIZE % 0x1000U) == 0U, "application size must be a multiple of 4KB");

static struct
{
    uint32_t expected;
    uint32_t written;
    uint32_t end_addr;
    bool meta_updating;
    uint8_t block_done[(BOOT_UF2_MAX_BLOCKS + 7U) / 8U];
    uint8_t unit_erased[(ERASE_UNIT_COUNT + 7U) / 8U];
} uf2;

static bool bit_test(uint8_t const* map, uint32_t index)
{
    return (map[index / 8U] & (uint8_t) (1U << (index % 8U))) != 0U;
}

static void bit_set(uint8_t* map, uint32_t index)
{
    map[index / 8U] |= (uint8_t) (1U << (index % 8U));
}

void Uf2_Init(void)
{
    memset(&uf2, 0, sizeof(uf2));
}

/* Erase the page holding addr unless it was erased during this transfer. */
static bool erase_page_once(uint32_t addr)
{
    uint32_t const unit = (addr - BOOT_APP_BASE) / ERASE_UNIT_SIZE;
    if (bit_test(uf2.unit_erased, unit))
    {
        return true;
    }

    uint32_t const page_size  = BootFlash_PageSize();
    uint32_t const page_start = addr - ((addr - BOOT_FLASH_BASE) % page_size);

    if (!BootFlash_Erase(page_start, page_size))
    {
        return false;
    }

    for (uint32_t offset = 0U; offset < page_size; offset += ERASE_UNIT_SIZE)
    {
        bit_set(uf2.unit_erased, (page_start + offset - BOOT_APP_BASE) / ERASE_UNIT_SIZE);
    }
    return true;
}

static bool block_acceptable(Uf2Block const* block)
{
    if (((block->flags & UF2_FLAG_FAMILY_ID) == 0U) || (block->family_id != BOOT_UF2_FAMILY_ID) || ((block->flags & UF2_FLAG_FILE_CONTAINER) != 0U))
    {
        return false;
    }
    if ((block->num_blocks == 0U) || (block->num_blocks > BOOT_UF2_MAX_BLOCKS) || (block->block_no >= block->num_blocks))
    {
        return false;
    }
    if ((uf2.expected != 0U) && (block->num_blocks != uf2.expected))
    {
        return false;
    }
    if ((block->flags & UF2_FLAG_NOT_MAIN_FLASH) != 0U)
    {
        return true; /* counted, not programmed */
    }
    /* num_blocks <= BOOT_UF2_MAX_BLOCKS keeps the whole image inside the application region. */
    return (block->payload_size == BOOT_UF2_PAYLOAD_SIZE) && (block->target_addr == (BOOT_APP_BASE + (block->block_no * BOOT_UF2_PAYLOAD_SIZE)));
}

Uf2BlockResult Uf2_WriteSector(uint8_t const* sector)
{
    Uf2Block const* const block = (Uf2Block const*) sector; /* TinyUSB buffers are 4-byte aligned */

    if ((block->magic_start0 != UF2_MAGIC_START0) || (block->magic_start1 != UF2_MAGIC_START1) || (block->magic_end != UF2_MAGIC_END))
    {
        return UF2_BLOCK_NOT_UF2;
    }
    if (!block_acceptable(block))
    {
        return UF2_BLOCK_REJECTED;
    }
    if (bit_test(uf2.block_done, block->block_no))
    {
        return UF2_BLOCK_DUPLICATE;
    }

    if ((block->flags & UF2_FLAG_NOT_MAIN_FLASH) == 0U)
    {
        if (!uf2.meta_updating)
        {
            if (!BootMeta_Write(BOOT_META_STATE_UPDATING, 0U, 0U))
            {
                return UF2_BLOCK_FLASH_ERROR;
            }
            uf2.meta_updating = true;
        }

        if (!erase_page_once(block->target_addr) || !BootFlash_Program(block->target_addr, block->data, block->payload_size))
        {
            return UF2_BLOCK_FLASH_ERROR;
        }

        uint32_t const end = block->target_addr + block->payload_size;
        if (end > uf2.end_addr)
        {
            uf2.end_addr = end;
        }
    }

    uf2.expected = block->num_blocks;
    bit_set(uf2.block_done, block->block_no);
    uf2.written++;

    return UF2_BLOCK_WRITTEN;
}

bool Uf2_IsComplete(void)
{
    return (uf2.expected != 0U) && (uf2.written == uf2.expected) && (uf2.end_addr > BOOT_APP_BASE);
}

uint32_t Uf2_ImageSize(void)
{
    return (uf2.end_addr > BOOT_APP_BASE) ? (uf2.end_addr - BOOT_APP_BASE) : 0U;
}

uint32_t Uf2_BlocksWritten(void)
{
    return uf2.written;
}

uint32_t Uf2_BlocksExpected(void)
{
    return uf2.expected;
}
