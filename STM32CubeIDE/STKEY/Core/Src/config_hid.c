/**
 ******************************************************************************
 * @file    config_hid.c
 * @brief   STKEY: configuration HID interface (Confiseur protocol)
 *
 * Reports are 32 bytes without report ID on a vendor-defined interface
 * (usage page 0xFF00), as on C4NDY_STK:
 * - report[0]: command 0xF0 .. 0xF3
 * - report[1]: 0x00 = read, 0x01 .. 0x05 = write (normal / upper layer /
 *   stick / LED colour / LED intensity on C4NDY_STK)
 *
 * Skeleton: the reports are only counted (g_stkey.config_reports) and the
 * first two bytes of the last one are kept (g_stkey.config_last_cmd). No
 * reply is sent yet. The commands are implemented together with the
 * settings storage.
 ******************************************************************************
 */

#include "config_hid.h"

#include "main.h"

void ConfigHid_OnReport(const uint8_t* report, uint16_t len)
{
    g_stkey.config_reports++;
    if (len >= 2U)
    {
        g_stkey.config_last_cmd = ((uint32_t) report[0] << 8) | report[1];
    }
}
