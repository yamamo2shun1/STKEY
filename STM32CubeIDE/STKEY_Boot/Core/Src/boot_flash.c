/**
 ******************************************************************************
 * @file    boot_flash.c
 * @brief   STKEY UF2 bootloader: internal Flash access and boot metadata
 *
 * - Pages are erased with HAL_FLASHEx_Erase, in whichever bank organisation
 *   the option bytes select (FLASH_OPTR.DBANK).
 * - Data is programmed one double word at a time and read back.
 * - The application is checked with the CRC peripheral in its reset
 *   configuration. Only this bootloader computes and checks the value.
 ******************************************************************************
 */

#include "boot_flash.h"

#include "boot_config.h"
#include "stm32g4xx_hal.h"

#include <string.h>

#define DUAL_BANK_PAGE_SIZE   0x800U   /* 2KB */
#define SINGLE_BANK_PAGE_SIZE 0x1000U  /* 4KB */
#define DUAL_BANK_BANK_SIZE   0x40000U /* 256KB */

static bool flash_dual_bank(void)
{
    return (READ_BIT(FLASH->OPTR, FLASH_OPTR_DBANK) != 0U);
}

uint32_t BootFlash_PageSize(void)
{
    return flash_dual_bank() ? DUAL_BANK_PAGE_SIZE : SINGLE_BANK_PAGE_SIZE;
}

static void flash_unlock(void)
{
    (void) HAL_FLASH_Unlock();
    /* Flags left over from earlier accesses make the next operation fail. */
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);
}

bool BootFlash_Erase(uint32_t addr, uint32_t size)
{
    if ((size == 0U) || (addr < BOOT_APP_BASE) || (addr >= BOOT_FLASH_END) || (size > (BOOT_FLASH_END - addr)))
    {
        /* Never erase the bootloader itself. */
        return false;
    }

    uint32_t const page_size = BootFlash_PageSize();
    uint32_t const first     = (addr - FLASH_BASE) / page_size;
    uint32_t const last      = ((addr + size - 1U) - FLASH_BASE) / page_size;
    bool ok                  = true;

    flash_unlock();

    for (uint32_t index = first; (index <= last) && ok; index++)
    {
        FLASH_EraseInitTypeDef erase = {0};
        uint32_t page_error          = 0U;

        erase.TypeErase = FLASH_TYPEERASE_PAGES;
        erase.NbPages   = 1U;

        if (flash_dual_bank())
        {
            uint32_t const pages_per_bank = DUAL_BANK_BANK_SIZE / DUAL_BANK_PAGE_SIZE;
            erase.Banks                   = (index < pages_per_bank) ? FLASH_BANK_1 : FLASH_BANK_2;
            erase.Page                    = index % pages_per_bank;
        }
        else
        {
            erase.Banks = FLASH_BANK_1;
            erase.Page  = index;
        }

        ok = (HAL_FLASHEx_Erase(&erase, &page_error) == HAL_OK);
    }

    HAL_FLASH_Lock();
    return ok;
}

bool BootFlash_Program(uint32_t addr, uint8_t const* data, uint32_t size)
{
    if (((addr % 8U) != 0U) || ((size % 8U) != 0U) || (addr < BOOT_APP_BASE) || (addr >= BOOT_FLASH_END) || (size > (BOOT_FLASH_END - addr)))
    {
        return false;
    }

    bool ok = true;

    flash_unlock();

    for (uint32_t offset = 0U; (offset < size) && ok; offset += 8U)
    {
        uint64_t value;
        memcpy(&value, &data[offset], sizeof(value));
        ok = (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, addr + offset, value) == HAL_OK);
    }

    HAL_FLASH_Lock();

    /* The data cache is disabled in UF2 mode, so this reads the array. */
    return ok && (memcmp((void const*) addr, data, size) == 0);
}

uint32_t BootFlash_Crc32(uint32_t addr, uint32_t size)
{
    __HAL_RCC_CRC_CLK_ENABLE();

    /* Reset configuration: polynomial 0x04C11DB7, initial value 0xFFFFFFFF, no bit reversal. */
    CRC->CR = CRC_CR_RESET;

    uint32_t const* word = (uint32_t const*) addr;
    for (uint32_t count = size / 4U; count > 0U; count--)
    {
        CRC->DR = *word++;
    }

    uint32_t const crc = CRC->DR;

    __HAL_RCC_CRC_FORCE_RESET();
    __HAL_RCC_CRC_RELEASE_RESET();
    __HAL_RCC_CRC_CLK_DISABLE();

    return crc;
}

bool BootMeta_Write(uint32_t state, uint32_t image_size, uint32_t image_crc)
{
    BootMeta meta;

    memset(&meta, 0, sizeof(meta));
    meta.magic      = BOOT_META_MAGIC;
    meta.version    = BOOT_META_VERSION;
    meta.state      = state;
    meta.app_base   = BOOT_APP_BASE;
    meta.image_size = image_size;
    meta.image_crc  = image_crc;

    /* The header lies in the first page of the metadata region. */
    if (!BootFlash_Erase(BOOT_META_BASE, sizeof(meta)))
    {
        return false;
    }
    return BootFlash_Program(BOOT_META_BASE, (uint8_t const*) &meta, sizeof(meta));
}

static bool vector_table_plausible(void)
{
    uint32_t const sp    = *(uint32_t const*) (BOOT_APP_BASE + 0U);
    uint32_t const reset = *(uint32_t const*) (BOOT_APP_BASE + 4U);

    bool const sp_ok    = (sp > BOOT_RAM_BASE) && (sp <= BOOT_RAM_END) && ((sp % 4U) == 0U);
    bool const reset_ok = ((reset & 1U) != 0U) && (reset > BOOT_APP_BASE) && (reset < (BOOT_APP_BASE + BOOT_APP_SIZE));

    return sp_ok && reset_ok;
}

static bool meta_erased(BootMeta const* meta)
{
    uint32_t const* word = (uint32_t const*) meta;
    for (uint32_t i = 0U; i < (sizeof(BootMeta) / 4U); i++)
    {
        if (word[i] != 0xFFFFFFFFUL)
        {
            return false;
        }
    }
    return true;
}

BootAppCheck Boot_CheckApplication(void)
{
    BootMeta const* const meta = (BootMeta const*) BOOT_META_BASE;

    if (meta_erased(meta))
    {
        /*
         * No UF2 update has happened since the metadata page was erased
         * (e.g. the application was written with J-Link). There is nothing
         * to check the image against, so only the vector table is checked.
         */
        return vector_table_plausible() ? BOOT_APP_OK_NO_META : BOOT_APP_NO_VECTOR;
    }

    if ((meta->magic != BOOT_META_MAGIC) || (meta->version != BOOT_META_VERSION) || (meta->app_base != BOOT_APP_BASE))
    {
        return BOOT_APP_META_INVALID;
    }
    if (meta->state == BOOT_META_STATE_UPDATING)
    {
        return BOOT_APP_UPDATE_UNFINISHED;
    }
    if ((meta->state != BOOT_META_STATE_VALID) || (meta->image_size == 0U) || (meta->image_size > BOOT_APP_SIZE) || ((meta->image_size % 4U) != 0U))
    {
        return BOOT_APP_META_INVALID;
    }
    if (!vector_table_plausible())
    {
        return BOOT_APP_NO_VECTOR;
    }
    if (BootFlash_Crc32(BOOT_APP_BASE, meta->image_size) != meta->image_crc)
    {
        return BOOT_APP_CRC_MISMATCH;
    }
    return BOOT_APP_OK;
}
