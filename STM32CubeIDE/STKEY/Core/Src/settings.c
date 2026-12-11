/**
 ******************************************************************************
 * @file    settings.c
 * @brief   STKEY: settings in internal Flash (keymaps, layout, LED values)
 *
 * Area: 0x0807B000 - 0x0807EFFF (16KB), between the application and the
 * boot metadata (STKEY_Boot/Core/Inc/boot_config.h). The bootloader never
 * writes it, so a firmware update keeps the settings.
 *
 * The area is a log of fixed-size records (SETTINGS_SLOTS slots):
 * - A save programs the next erased slot. When the area is full it is
 *   erased (all pages) and the record goes into slot 0.
 * - At start-up the last valid record (magic, version, size, CRC) is used.
 *   A record cut off by a power loss is skipped; with no valid record the
 *   defaults are used.
 * - CRC: CRC peripheral in its reset configuration (as STKEY_Boot).
 *
 * In dual-bank mode (FLASH_OPTR.DBANK = 1, 2KB pages) the area is in bank 2
 * while the code runs from bank 1, so the CPU keeps running during an
 * erase. In single-bank mode (4KB pages) it stalls for the erase.
 ******************************************************************************
 */

#include "settings.h"

#include "keyboard.h"
#include "main.h"

#include <stddef.h>
#include <string.h>

#define SETTINGS_BASE         0x0807B000UL
#define SETTINGS_SIZE         0x4000UL /* 16KB */
#define SETTINGS_MAGIC        0x31534B53UL /* "SKS1" */
#define SETTINGS_VERSION      1U
#define ERASED_WORD           0xFFFFFFFFUL

#define DUAL_BANK_PAGE_SIZE   0x800U   /* 2KB */
#define SINGLE_BANK_PAGE_SIZE 0x1000U  /* 4KB */
#define DUAL_BANK_BANK_SIZE   0x40000U /* 256KB */

typedef struct
{
    uint8_t layout;
    uint8_t intensity[KEYMAP_LAYOUTS];
    uint8_t reserved;
    KeyEntry normal[KEYMAP_LAYOUTS][KEYMAP_ROWS][KEYMAP_COLS];
    KeyEntry upper[KEYMAP_LAYOUTS][KEYMAP_ROWS][KEYMAP_COLS];
    KeyEntry stick[KEYMAP_LAYOUTS][KEYMAP_STICKS][KEYMAP_STICK_DIRS];
    uint8_t led[KEYMAP_LAYOUTS][SETTINGS_LED_COLORS][3];
} SettingsData;

#define RECORD_HEADER_SIZE 16U
#define RECORD_PAD         ((8U - ((RECORD_HEADER_SIZE + sizeof(SettingsData) + 4U) % 8U)) % 8U)

typedef struct
{
    uint32_t magic;
    uint16_t version;
    uint16_t size; /* sizeof(SettingsData) */
    uint32_t seq;  /* +1 per save */
    uint32_t reserved;
    SettingsData data;
    uint8_t pad[RECORD_PAD];
    uint32_t crc; /* over everything before it */
} SettingsRecord;

_Static_assert(offsetof(SettingsRecord, data) == RECORD_HEADER_SIZE, "record header");
_Static_assert((sizeof(SettingsRecord) % 8U) == 0U, "records are programmed in double words");
_Static_assert(offsetof(SettingsRecord, crc) == (sizeof(SettingsRecord) - 4U), "CRC is the last word");

#define SETTINGS_SLOTS (SETTINGS_SIZE / sizeof(SettingsRecord))

/* clang-format off */
static const uint8_t default_led[SETTINGS_LED_COLORS][3] = {
    {0xFF, 0xFF, 0xFF}, /* normal */
    {0x00, 0xFF, 0xFF}, /* upper */
    {0xFF, 0x00, 0x8C}, /* shift */
};
/* clang-format on */

static uint8_t led_color[KEYMAP_LAYOUTS][SETTINGS_LED_COLORS][3];
static uint8_t led_intensity[KEYMAP_LAYOUTS];
static SettingsData saved; /* contents of the last valid record (or the defaults) */
static uint32_t last_seq;

/*--------------------------------------------------------------------
 * Flash access
 *--------------------------------------------------------------------*/
static bool flash_dual_bank(void)
{
    return (READ_BIT(FLASH->OPTR, FLASH_OPTR_DBANK) != 0U);
}

/* Reset the Flash data cache, so the CPU reads what was just erased / programmed. */
static void flash_flush_data_cache(void)
{
    if (READ_BIT(FLASH->ACR, FLASH_ACR_DCEN) != 0U)
    {
        __HAL_FLASH_DATA_CACHE_DISABLE();
        __HAL_FLASH_DATA_CACHE_RESET();
        __HAL_FLASH_DATA_CACHE_ENABLE();
    }
}

static bool flash_erase_area(void)
{
    uint32_t const page_size = flash_dual_bank() ? DUAL_BANK_PAGE_SIZE : SINGLE_BANK_PAGE_SIZE;
    uint32_t const first     = (SETTINGS_BASE - FLASH_BASE) / page_size;
    uint32_t const last      = (SETTINGS_BASE + SETTINGS_SIZE - 1U - FLASH_BASE) / page_size;
    bool ok                  = true;

    (void) HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);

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
    flash_flush_data_cache();
    return ok;
}

static bool flash_program(uint32_t addr, const void* data, uint32_t size)
{
    uint8_t const* const bytes = (uint8_t const*) data;
    bool ok                    = true;

    (void) HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);

    for (uint32_t offset = 0U; (offset < size) && ok; offset += 8U)
    {
        uint64_t value;
        memcpy(&value, &bytes[offset], sizeof(value));
        ok = (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, addr + offset, value) == HAL_OK);
    }

    HAL_FLASH_Lock();
    flash_flush_data_cache();
    return ok && (memcmp((void const*) addr, data, size) == 0);
}

static uint32_t crc32(const void* data, uint32_t size)
{
    __HAL_RCC_CRC_CLK_ENABLE();
    CRC->CR = CRC_CR_RESET; /* polynomial 0x04C11DB7, initial value 0xFFFFFFFF, no bit reversal */

    uint32_t const* word = (uint32_t const*) data;
    for (uint32_t count = size / 4U; count > 0U; count--)
    {
        CRC->DR = *word++;
    }
    uint32_t const crc = CRC->DR;

    __HAL_RCC_CRC_CLK_DISABLE();
    return crc;
}

/*--------------------------------------------------------------------
 * Records
 *--------------------------------------------------------------------*/
static const SettingsRecord* slot_record(uint32_t slot)
{
    return (const SettingsRecord*) (SETTINGS_BASE + (slot * sizeof(SettingsRecord)));
}

static bool record_valid(const SettingsRecord* record)
{
    return (record->magic == SETTINGS_MAGIC) && (record->version == SETTINGS_VERSION) && (record->size == sizeof(SettingsData)) &&
           (record->crc == crc32(record, offsetof(SettingsRecord, crc)));
}

static bool slot_erased(uint32_t slot)
{
    uint32_t const* word = (uint32_t const*) slot_record(slot);
    for (uint32_t i = 0; i < (sizeof(SettingsRecord) / 4U); i++)
    {
        if (word[i] != ERASED_WORD)
        {
            return false;
        }
    }
    return true;
}

/* Last valid record (NULL if none); *next = first slot after the used ones. */
static const SettingsRecord* find_last(uint32_t* next)
{
    const SettingsRecord* last = NULL;
    uint32_t slot;

    for (slot = 0U; slot < SETTINGS_SLOTS; slot++)
    {
        const SettingsRecord* const record = slot_record(slot);
        if (record->magic == ERASED_WORD)
        {
            break; /* records are written in order: the rest is unused */
        }
        if (record_valid(record))
        {
            last = record;
        }
    }
    *next = slot;
    return last;
}

static bool write_record(const SettingsData* data)
{
    SettingsRecord record;
    uint32_t next;

    memset(&record, 0xFF, sizeof(record));
    record.magic    = SETTINGS_MAGIC;
    record.version  = SETTINGS_VERSION;
    record.size     = sizeof(SettingsData);
    record.seq      = last_seq + 1U;
    record.reserved = 0U;
    record.data     = *data;
    record.crc      = crc32(&record, offsetof(SettingsRecord, crc));

    (void) find_last(&next);
    bool ok = true;
    if ((next >= SETTINGS_SLOTS) || !slot_erased(next))
    {
        ok   = flash_erase_area();
        next = 0U;
    }
    ok = ok && flash_program((uint32_t) slot_record(next), &record, sizeof(record));

    if (ok)
    {
        saved    = *data;
        last_seq = record.seq;
        g_stkey.settings_seq = last_seq;
        g_stkey.settings_saves++;
    }
    else
    {
        g_stkey.settings_errors++;
    }
    return ok;
}

/*--------------------------------------------------------------------
 * Current values <-> SettingsData
 *--------------------------------------------------------------------*/
static void gather(SettingsData* data)
{
    memset(data, 0, sizeof(*data));
    data->layout = Keyboard_GetLayout();
    memcpy(data->intensity, led_intensity, sizeof(data->intensity));
    memcpy(data->normal, g_keymap_normal, sizeof(data->normal));
    memcpy(data->upper, g_keymap_upper, sizeof(data->upper));
    memcpy(data->stick, g_keymap_stick, sizeof(data->stick));
    memcpy(data->led, led_color, sizeof(data->led));
}

static void apply(const SettingsData* data)
{
    Keyboard_SetLayout((data->layout < KEYMAP_LAYOUTS) ? data->layout : 0U);
    memcpy(led_intensity, data->intensity, sizeof(led_intensity));
    memcpy(g_keymap_normal, data->normal, sizeof(g_keymap_normal));
    memcpy(g_keymap_upper, data->upper, sizeof(g_keymap_upper));
    memcpy(g_keymap_stick, data->stick, sizeof(g_keymap_stick));
    memcpy(led_color, data->led, sizeof(led_color));
}

static void load_defaults(void)
{
    Keymap_LoadDefaults();
    Keyboard_SetLayout(0U);
    for (uint32_t l = 0; l < KEYMAP_LAYOUTS; l++)
    {
        led_intensity[l] = 0x80U; /* 50% */
        memcpy(led_color[l], default_led, sizeof(default_led));
    }
}

/*--------------------------------------------------------------------
 * API
 *--------------------------------------------------------------------*/
void Settings_Init(void)
{
    uint32_t next;
    const SettingsRecord* const record = find_last(&next);

    load_defaults();
    if (record != NULL)
    {
        apply(&record->data);
        last_seq                = record->seq;
        g_stkey.settings_source = 1U;
    }
    gather(&saved);
    g_stkey.settings_seq = last_seq;
}

bool Settings_SaveAll(void)
{
    SettingsData data;
    gather(&data);
    return write_record(&data);
}

bool Settings_SaveLayout(uint8_t layout)
{
    if (saved.layout == layout)
    {
        return true;
    }
    SettingsData data = saved;
    data.layout       = layout;
    return write_record(&data);
}

bool Settings_FactoryReset(void)
{
    load_defaults();
    return Settings_SaveAll();
}

void Settings_GetLedColor(uint8_t layout, uint8_t color, uint8_t rgb[3])
{
    if ((layout < KEYMAP_LAYOUTS) && (color < SETTINGS_LED_COLORS))
    {
        memcpy(rgb, led_color[layout][color], 3);
    }
    else
    {
        memset(rgb, 0, 3);
    }
}

void Settings_SetLedColor(uint8_t layout, uint8_t color, const uint8_t rgb[3])
{
    if ((layout < KEYMAP_LAYOUTS) && (color < SETTINGS_LED_COLORS))
    {
        memcpy(led_color[layout][color], rgb, 3);
    }
}

uint8_t Settings_GetIntensity(uint8_t layout)
{
    return (layout < KEYMAP_LAYOUTS) ? led_intensity[layout] : 0U;
}

void Settings_SetIntensity(uint8_t layout, uint8_t value)
{
    if (layout < KEYMAP_LAYOUTS)
    {
        led_intensity[layout] = value;
    }
}
