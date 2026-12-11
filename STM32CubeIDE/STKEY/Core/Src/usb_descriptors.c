/**
 ******************************************************************************
 * @file    usb_descriptors.c
 * @brief   USB descriptors (STKEY: boot keyboard + configuration HID + MIDI)
 *
 * Interfaces:
 *   0    HID boot keyboard, 8-byte report without report ID (EP 0x81, 1ms)
 *   1    HID configuration, vendor usage page 0xFF00, 32-byte IN / OUT reports
 *        without report ID (EP 0x02 / 0x82, 10ms). Same layout as the
 *        C4NDY_STK interface used by Confiseur.
 *   2, 3 MIDI (Audio Control + MIDI Streaming, EP 0x03 / 0x83)
 ******************************************************************************
 */

#include "main.h"
#include "tusb.h"
#include "usb_device.h"

#include <string.h>

#define USB_VID 0x31BF /* Yamamoto Works Ltd. */
#define USB_PID 0x0005 /* STKEY */

enum
{
    ITF_NUM_KEYBOARD = 0,
    ITF_NUM_CONFIG,
    ITF_NUM_MIDI,           /* Audio Control */
    ITF_NUM_MIDI_STREAMING, /* MIDI Streaming */
    ITF_NUM_TOTAL
};

#define EPNUM_KEYBOARD   0x81
#define EPNUM_CONFIG_OUT 0x02
#define EPNUM_CONFIG_IN  0x82
#define EPNUM_MIDI_OUT   0x03
#define EPNUM_MIDI_IN    0x83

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
    .idVendor           = USB_VID,
    .idProduct          = USB_PID,
    .bcdDevice          = STKEY_FW_BCD, /* firmware version */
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
 * HID report descriptor
 *--------------------------------------------------------------------*/
static uint8_t const desc_hid_keyboard_report[] = {
    TUD_HID_REPORT_DESC_KEYBOARD(),
};

static uint8_t const desc_hid_config_report[] = {
    TUD_HID_REPORT_DESC_GENERIC_INOUT(USB_CONFIG_REPORT_SIZE),
};

/* HID instances follow the interface order: 0 = keyboard, 1 = configuration. */
uint8_t const* tud_hid_descriptor_report_cb(uint8_t instance)
{
    return (instance == USB_HID_INSTANCE_CONFIG) ? desc_hid_config_report : desc_hid_keyboard_report;
}

/*--------------------------------------------------------------------
 * Configuration descriptor
 *--------------------------------------------------------------------*/
#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_HID_DESC_LEN + TUD_HID_INOUT_DESC_LEN + TUD_MIDI_DESC_LEN)

static uint8_t const desc_configuration[] = {
    /* Config number, interface count, string index, total length, attribute, power in mA */
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 100),
    /* Interface number, string index, protocol, report descriptor len, EP In address, size, polling interval (ms) */
    TUD_HID_DESCRIPTOR(ITF_NUM_KEYBOARD, 0, HID_ITF_PROTOCOL_KEYBOARD, sizeof(desc_hid_keyboard_report), EPNUM_KEYBOARD, 8, 1),
    /* Interface number, string index, protocol, report descriptor len, EP Out, EP In, size, polling interval (ms) */
    TUD_HID_INOUT_DESCRIPTOR(ITF_NUM_CONFIG, 0, HID_ITF_PROTOCOL_NONE, sizeof(desc_hid_config_report), EPNUM_CONFIG_OUT, EPNUM_CONFIG_IN, USB_CONFIG_REPORT_SIZE, 10),
    /* Interface number (Audio Control, MIDI Streaming = +1), string index, EP Out, EP In, size */
    TUD_MIDI_DESCRIPTOR(ITF_NUM_MIDI, 0, EPNUM_MIDI_OUT, EPNUM_MIDI_IN, CFG_TUD_MIDI_EP_BUFSIZE),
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
    "STKEY",               /* 2: Product */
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
