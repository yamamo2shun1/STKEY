/**
 ******************************************************************************
 * @file    settings.c
 * @brief   STKEY: settings in internal Flash (keymaps, layout, LED values, MIDI, sticks)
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
 * - Version 2 (firmware 0.9.3) adds the MIDI channel and CC numbers
 *   at the end of the data, so its records are longer and the slots are at
 *   other addresses. Without a version 2 record the last valid version 1
 *   record (440 bytes per slot) is loaded, with the MIDI defaults. Whenever
 *   the area holds no version 2 record but is not empty, the first save
 *   erases it before writing, so version 1 and 2 records are never mixed.
 * - Version 3 (firmware 0.9.4) adds the Upper CC (one byte) after the encoder CC numbers.
 *   Its records have the same size as version 2 (the byte takes one byte of
 *   the padding), so both are read from the same slots: a version 2 record
 *   is loaded with the default Upper CC, and the next save is version 3.
 * - Version 4 (firmware 0.9.5) adds the encoder output modes (two bytes, 2 bits per encoder
 *   and side) after the Upper CC, again in the padding: records keep the
 *   448-byte slots. Version 2 and 3 records are loaded with the defaults for
 *   what they lack (absolute output), and the next save is version 4.
 * - Version 5 (firmware 0.9.6) adds the upper layer of the sticks after the
 *   output modes. It does not fit into the padding, so the records are longer
 *   (520 bytes) and the slots are at other addresses again. Without a version 5
 *   record the last valid version 2 - 4 record (448 bytes per slot) is loaded,
 *   then version 1, with the normal stick entries in the upper layer too (as
 *   those versions worked). As above, the first save erases the area first.
 * - Firmware 0.9.7 keeps the stick boundary in the byte after the intensities,
 *   which every earlier firmware wrote as 0. The version stays 5: 0 (a record
 *   of earlier firmware) is loaded as the default, and firmware 0.9.6 still
 *   reads the records of 0.9.7.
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
#define SETTINGS_VERSION      5U
#define SETTINGS_VERSION_V4   4U
#define SETTINGS_VERSION_V3   3U
#define SETTINGS_VERSION_V2   2U
#define SETTINGS_VERSION_V1   1U
#define ERASED_WORD           0xFFFFFFFFUL

#define DUAL_BANK_PAGE_SIZE   0x800U   /* 2KB */
#define SINGLE_BANK_PAGE_SIZE 0x1000U  /* 4KB */
#define DUAL_BANK_BANK_SIZE   0x40000U /* 256KB */

/* Version 1 data (firmware 0.9.0 - 0.9.2). Version 2 starts with the same bytes. */
typedef struct
{
    uint8_t layout;
    uint8_t intensity[KEYMAP_LAYOUTS];
    uint8_t reserved;
    KeyEntry normal[KEYMAP_LAYOUTS][KEYMAP_ROWS][KEYMAP_COLS];
    KeyEntry upper[KEYMAP_LAYOUTS][KEYMAP_ROWS][KEYMAP_COLS];
    KeyEntry stick[KEYMAP_LAYOUTS][KEYMAP_STICKS][KEYMAP_STICK_DIRS];
    uint8_t led[KEYMAP_LAYOUTS][SETTINGS_LED_COLORS][3];
} SettingsDataV1;

typedef struct
{
    uint8_t layout;
    uint8_t intensity[KEYMAP_LAYOUTS];
    uint8_t stick_boundary; /* 0.5 deg; 0 = default (written before firmware 0.9.7) */
    KeyEntry normal[KEYMAP_LAYOUTS][KEYMAP_ROWS][KEYMAP_COLS];
    KeyEntry upper[KEYMAP_LAYOUTS][KEYMAP_ROWS][KEYMAP_COLS];
    KeyEntry stick[KEYMAP_LAYOUTS][KEYMAP_STICKS][KEYMAP_STICK_DIRS];
    uint8_t led[KEYMAP_LAYOUTS][SETTINGS_LED_COLORS][3];
    uint8_t midi_channel;                                    /* 0 - 15 */
    uint8_t midi_cc[SETTINGS_ENCODERS][SETTINGS_ENC_SIDES]; /* 0 - 127 */
    uint8_t upper_cc;                                        /* version 3: CC number, + SETTINGS_UPPER_CC_OFF */
    uint8_t midi_mode[SETTINGS_ENC_SIDES];                   /* version 4: bits 2n .. 2n+1 = ENC(n+1), SETTINGS_MIDI_* */
    KeyEntry stick_upper[KEYMAP_LAYOUTS][KEYMAP_STICKS][KEYMAP_STICK_DIRS]; /* version 5 */
} SettingsData;

_Static_assert(offsetof(SettingsData, midi_channel) == sizeof(SettingsDataV1), "version 2 starts with the version 1 data");

/* Version 2 - 4 data are the first bytes of SettingsData, up to these sizes. */
#define DATA_SIZE_V2 offsetof(SettingsData, upper_cc)
#define DATA_SIZE_V3 offsetof(SettingsData, midi_mode)
#define DATA_SIZE_V4 offsetof(SettingsData, stick_upper)

#define RECORD_HEADER_SIZE 16U
#define RECORD_PAD         ((8U - ((RECORD_HEADER_SIZE + sizeof(SettingsData) + 4U) % 8U)) % 8U)
#define RECORD_PAD_V4      ((8U - ((RECORD_HEADER_SIZE + DATA_SIZE_V4 + 4U) % 8U)) % 8U)
#define RECORD_PAD_V1      ((8U - ((RECORD_HEADER_SIZE + sizeof(SettingsDataV1) + 4U) % 8U)) % 8U)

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

/* Version 2 - 4 (firmware 0.9.3 - 0.9.5) */
typedef struct
{
    uint32_t magic;
    uint16_t version;
    uint16_t size; /* DATA_SIZE_V2 - DATA_SIZE_V4 */
    uint32_t seq;
    uint32_t reserved;
    uint8_t data[DATA_SIZE_V4];
    uint8_t pad[RECORD_PAD_V4];
    uint32_t crc;
} SettingsRecordV4;

typedef struct
{
    uint32_t magic;
    uint16_t version;
    uint16_t size;
    uint32_t seq;
    uint32_t reserved;
    SettingsDataV1 data;
    uint8_t pad[RECORD_PAD_V1];
    uint32_t crc;
} SettingsRecordV1;

_Static_assert(offsetof(SettingsRecord, data) == RECORD_HEADER_SIZE, "record header");
_Static_assert(sizeof(SettingsRecordV1) == 440U, "version 1 records as written by firmware 0.9.0 - 0.9.2");
_Static_assert((sizeof(SettingsRecord) % 8U) == 0U, "records are programmed in double words");
_Static_assert(sizeof(SettingsRecordV4) == 448U, "version 2, 3 and 4 records as written by firmware 0.9.3 - 0.9.5");
_Static_assert(sizeof(SettingsRecord) == 520U, "version 5 records");
_Static_assert(offsetof(SettingsRecord, crc) == (sizeof(SettingsRecord) - 4U), "CRC is the last word");

#define SETTINGS_SLOTS    (SETTINGS_SIZE / sizeof(SettingsRecord))
#define SETTINGS_SLOTS_V4 (SETTINGS_SIZE / sizeof(SettingsRecordV4))
#define SETTINGS_SLOTS_V1 (SETTINGS_SIZE / sizeof(SettingsRecordV1))

/* clang-format off */
static const uint8_t default_led[SETTINGS_LED_COLORS][3] = {
    {0xFF, 0xFF, 0xFF}, /* normal */
    {0x00, 0xFF, 0xFF}, /* upper */
    {0x00, 0x40, 0xFF}, /* shift: on STKEY the colour of absolute value 0 (encoder_midi.c) */
};
/* clang-format on */

static uint8_t led_color[KEYMAP_LAYOUTS][SETTINGS_LED_COLORS][3];
static uint8_t led_intensity[KEYMAP_LAYOUTS];
static uint8_t midi_channel;
static uint8_t midi_cc[SETTINGS_ENCODERS][SETTINGS_ENC_SIDES];
static uint8_t upper_cc;
static uint8_t midi_mode[SETTINGS_ENCODERS][SETTINGS_ENC_SIDES];
static uint8_t stick_boundary; /* 0.5 deg */
static SettingsData saved; /* contents of the last valid record (or the defaults) */
static uint32_t last_seq;
static bool erase_before_save; /* the area holds other records (version 1 - 4 or broken ones) */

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

/* Version 2 data ends before upper_cc, version 3 data before midi_mode, version 4 data before stick_upper. */
static bool record_valid_v4(const SettingsRecordV4* record)
{
    bool const v4 = (record->version == SETTINGS_VERSION_V4) && (record->size == DATA_SIZE_V4);
    bool const v3 = (record->version == SETTINGS_VERSION_V3) && (record->size == DATA_SIZE_V3);
    bool const v2 = (record->version == SETTINGS_VERSION_V2) && (record->size == DATA_SIZE_V2);
    return (record->magic == SETTINGS_MAGIC) && (v4 || v3 || v2) &&
           (record->crc == crc32(record, offsetof(SettingsRecordV4, crc)));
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

/* Last valid version 1 record (NULL if none), for the first start after an update from 0.9.2 or earlier. */
static const SettingsRecordV1* find_last_v1(void)
{
    const SettingsRecordV1* last = NULL;

    for (uint32_t slot = 0U; slot < SETTINGS_SLOTS_V1; slot++)
    {
        const SettingsRecordV1* const record = (const SettingsRecordV1*) (SETTINGS_BASE + (slot * sizeof(SettingsRecordV1)));
        if (record->magic == ERASED_WORD)
        {
            break;
        }
        if ((record->magic == SETTINGS_MAGIC) && (record->version == SETTINGS_VERSION_V1) && (record->size == sizeof(SettingsDataV1)) &&
            (record->crc == crc32(record, offsetof(SettingsRecordV1, crc))))
        {
            last = record;
        }
    }
    return last;
}

/* Last valid version 2 - 4 record (NULL if none), for the first start after an update from 0.9.3 - 0.9.5. */
static const SettingsRecordV4* find_last_v4(void)
{
    const SettingsRecordV4* last = NULL;

    for (uint32_t slot = 0U; slot < SETTINGS_SLOTS_V4; slot++)
    {
        const SettingsRecordV4* const record = (const SettingsRecordV4*) (SETTINGS_BASE + (slot * sizeof(SettingsRecordV4)));
        if (record->magic == ERASED_WORD)
        {
            break;
        }
        if (record_valid_v4(record))
        {
            last = record;
        }
    }
    return last;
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
    if (erase_before_save || (next >= SETTINGS_SLOTS) || !slot_erased(next))
    {
        ok   = flash_erase_area();
        next = 0U;
        if (ok)
        {
            erase_before_save = false;
        }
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
    data->stick_boundary = stick_boundary;
    memcpy(data->normal, g_keymap_normal, sizeof(data->normal));
    memcpy(data->upper, g_keymap_upper, sizeof(data->upper));
    memcpy(data->stick, g_keymap_stick, sizeof(data->stick));
    memcpy(data->led, led_color, sizeof(data->led));
    data->midi_channel = midi_channel;
    memcpy(data->midi_cc, midi_cc, sizeof(data->midi_cc));
    data->upper_cc = upper_cc;
    for (uint32_t s = 0; s < SETTINGS_ENC_SIDES; s++)
    {
        uint8_t packed = 0U;
        for (uint32_t n = 0; n < SETTINGS_ENCODERS; n++)
        {
            packed |= (uint8_t) (midi_mode[n][s] << (2U * n));
        }
        data->midi_mode[s] = packed;
    }
    memcpy(data->stick_upper, g_keymap_stick_upper, sizeof(data->stick_upper));
}

static void apply(const SettingsData* data)
{
    Keyboard_SetLayout((data->layout < KEYMAP_LAYOUTS) ? data->layout : 0U);
    memcpy(led_intensity, data->intensity, sizeof(led_intensity));
    Settings_SetStickBoundary(data->stick_boundary); /* 0 (earlier firmware) is ignored: load_defaults() has set the default */
    memcpy(g_keymap_normal, data->normal, sizeof(g_keymap_normal));
    memcpy(g_keymap_upper, data->upper, sizeof(g_keymap_upper));
    memcpy(g_keymap_stick, data->stick, sizeof(g_keymap_stick));
    memcpy(led_color, data->led, sizeof(led_color));
    midi_channel = data->midi_channel & 0x0FU;
    for (uint32_t n = 0; n < SETTINGS_ENCODERS; n++)
    {
        for (uint32_t s = 0; s < SETTINGS_ENC_SIDES; s++)
        {
            midi_cc[n][s] = data->midi_cc[n][s] & 0x7FU;
        }
    }
    upper_cc = data->upper_cc;
    for (uint32_t s = 0; s < SETTINGS_ENC_SIDES; s++)
    {
        for (uint32_t n = 0; n < SETTINGS_ENCODERS; n++)
        {
            midi_mode[n][s] = (uint8_t) ((data->midi_mode[s] >> (2U * n)) & 0x03U);
        }
    }
    memcpy(g_keymap_stick_upper, data->stick_upper, sizeof(g_keymap_stick_upper));
}

/*
 * Data of a version 1 - 4 record: the first `size` bytes of SettingsData. The rest keeps the defaults
 * (call after load_defaults()), except that the sticks get their normal entries in the upper layer.
 */
static void apply_old(const void* old, uint32_t size)
{
    SettingsData data;
    gather(&data);
    memcpy(&data, old, size);
    memcpy(data.stick_upper, data.stick, sizeof(data.stick_upper));
    apply(&data);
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
    midi_channel = 0U; /* channel 1 */
    for (uint32_t n = 0; n < SETTINGS_ENCODERS; n++)
    {
        midi_cc[n][0] = (uint8_t) (16U + n); /* left:  CC16 - 19 */
        midi_cc[n][1] = (uint8_t) (20U + n); /* right: CC20 - 23 */
    }
    upper_cc = SETTINGS_UPPER_CC_DEFAULT;
    memset(midi_mode, SETTINGS_MIDI_ABSOLUTE, sizeof(midi_mode));
    stick_boundary = SETTINGS_STICK_BOUNDARY_DEFAULT;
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
    else
    {
        erase_before_save                = !slot_erased(0U);
        const SettingsRecordV4* const v4 = find_last_v4();
        const SettingsRecordV1* const v1 = (v4 == NULL) ? find_last_v1() : NULL;
        if (v4 != NULL)
        {
            apply_old(v4->data, v4->size); /* record_valid_v4() checked size against the version */
            last_seq                = v4->seq;
            g_stkey.settings_source = 3U;
        }
        else if (v1 != NULL)
        {
            apply_old(&v1->data, sizeof(v1->data));
            last_seq                = v1->seq;
            g_stkey.settings_source = 2U;
        }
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

uint8_t Settings_GetMidiChannel(void)
{
    return midi_channel;
}

void Settings_SetMidiChannel(uint8_t channel)
{
    midi_channel = channel & 0x0FU;
}

uint8_t Settings_GetMidiCc(uint8_t encoder, uint8_t side)
{
    return ((encoder < SETTINGS_ENCODERS) && (side < SETTINGS_ENC_SIDES)) ? midi_cc[encoder][side] : 0U;
}

void Settings_SetMidiCc(uint8_t encoder, uint8_t side, uint8_t cc)
{
    if ((encoder < SETTINGS_ENCODERS) && (side < SETTINGS_ENC_SIDES))
    {
        midi_cc[encoder][side] = cc & 0x7FU;
    }
}

uint8_t Settings_GetUpperCc(void)
{
    return upper_cc;
}

void Settings_SetUpperCc(uint8_t value)
{
    upper_cc = value & (SETTINGS_UPPER_CC_OFF | 0x7FU);
}

uint8_t Settings_GetMidiMode(uint8_t encoder, uint8_t side)
{
    return ((encoder < SETTINGS_ENCODERS) && (side < SETTINGS_ENC_SIDES)) ? midi_mode[encoder][side] : SETTINGS_MIDI_ABSOLUTE;
}

void Settings_SetMidiMode(uint8_t encoder, uint8_t side, uint8_t mode)
{
    if ((encoder < SETTINGS_ENCODERS) && (side < SETTINGS_ENC_SIDES) && (mode < SETTINGS_MIDI_MODES))
    {
        midi_mode[encoder][side] = mode;
    }
}

uint8_t Settings_GetStickBoundary(void)
{
    return stick_boundary;
}

void Settings_SetStickBoundary(uint8_t half_degrees)
{
    if ((half_degrees >= SETTINGS_STICK_BOUNDARY_MIN) && (half_degrees <= SETTINGS_STICK_BOUNDARY_MAX))
    {
        stick_boundary = half_degrees;
    }
}
