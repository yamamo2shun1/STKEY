/**
 ******************************************************************************
 * @file    usb_descriptors.c
 * @brief   USB descriptors (STKEY UF2 bootloader: mass storage)
 ******************************************************************************
 */

#include "boot_config.h"
#include "main.h"
#include "tusb.h"

#include <string.h>

enum
{
    ITF_NUM_MSC = 0,
    ITF_NUM_TOTAL
};

#define EPNUM_MSC_OUT 0x01
#define EPNUM_MSC_IN  0x81

enum
{
    STRID_LANGID = 0,
    STRID_MANUFACTURER,
    STRID_PRODUCT,
    STRID_SERIAL,
};

/*--------------------------------------------------------------------
 * Device descriptor
 *--------------------------------------------------------------------*/
static tusb_desc_device_t const desc_device = {
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = 0x0200,
    .bDeviceClass       = 0x00,
    .bDeviceSubClass    = 0x00,
    .bDeviceProtocol    = 0x00,
    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor           = BOOT_USB_VID,
    .idProduct          = BOOT_USB_PID,
    .bcdDevice          = BOOT_USB_BCD_DEVICE,
    .iManufacturer      = STRID_MANUFACTURER,
    .iProduct           = STRID_PRODUCT,
    .iSerialNumber      = STRID_SERIAL,
    .bNumConfigurations = 0x01,
};

uint8_t const* tud_descriptor_device_cb(void)
{
    return (uint8_t const*) &desc_device;
}

/*--------------------------------------------------------------------
 * Configuration descriptor
 *--------------------------------------------------------------------*/
#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_MSC_DESC_LEN)

static uint8_t const desc_configuration[] = {
    /* Config number, interface count, string index, total length, attribute, power in mA */
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 100),
    /* Interface number, string index, EP Out, EP In, EP size (full speed bulk) */
    TUD_MSC_DESCRIPTOR(ITF_NUM_MSC, 0, EPNUM_MSC_OUT, EPNUM_MSC_IN, 64),
};

uint8_t const* tud_descriptor_configuration_cb(uint8_t index)
{
    (void) index;
    return desc_configuration;
}

/*--------------------------------------------------------------------
 * String descriptors
 *--------------------------------------------------------------------*/
static char const* const string_desc_arr[] = {
    NULL,                  /* 0: language ID (handled below) */
    "Yamamoto Works Ltd.", /* 1: Manufacturer */
    "STKEY UF2 Bootloader", /* 2: Product */
    NULL,                  /* 3: Serial (MCU unique ID) */
};

#define DESC_STR_MAX_CHARS 32
static uint16_t desc_str[DESC_STR_MAX_CHARS + 1];

/* 96-bit unique device ID -> 24 hex characters */
static size_t usb_get_serial(uint16_t* dst, size_t max_chars)
{
    static char const hex[] = "0123456789ABCDEF";
    uint32_t const uid[3]   = {
        *(uint32_t const*) (UID_BASE + 0U),
        *(uint32_t const*) (UID_BASE + 4U),
        *(uint32_t const*) (UID_BASE + 8U),
    };

    size_t count = 0;
    for (size_t word = 0; word < 3U; word++)
    {
        for (int shift = 28; shift >= 0; shift -= 4)
        {
            if (count >= max_chars)
            {
                return count;
            }
            dst[count++] = (uint16_t) hex[(uid[word] >> shift) & 0xFU];
        }
    }
    return count;
}

uint16_t const* tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    (void) langid;
    size_t chr_count;

    switch (index)
    {
    case STRID_LANGID:
        desc_str[1] = 0x0409; /* English (United States) */
        chr_count   = 1;
        break;

    case STRID_SERIAL:
        chr_count = usb_get_serial(&desc_str[1], DESC_STR_MAX_CHARS);
        break;

    default:
        if (index >= (sizeof(string_desc_arr) / sizeof(string_desc_arr[0])) || (string_desc_arr[index] == NULL))
        {
            return NULL;
        }
        {
            char const* str = string_desc_arr[index];
            chr_count       = strlen(str);
            if (chr_count > DESC_STR_MAX_CHARS)
            {
                chr_count = DESC_STR_MAX_CHARS;
            }
            for (size_t i = 0; i < chr_count; i++)
            {
                desc_str[1 + i] = (uint16_t) str[i];
            }
        }
        break;
    }

    /* first byte: length (including header), second byte: descriptor type */
    desc_str[0] = (uint16_t) ((TUSB_DESC_STRING << 8) | (2U * chr_count + 2U));
    return desc_str;
}
