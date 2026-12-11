/**
 ******************************************************************************
 * @file    config_hid.h
 * @brief   STKEY: configuration HID interface (Confiseur protocol)
 ******************************************************************************
 */

#ifndef CONFIG_HID_H_
#define CONFIG_HID_H_

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>

    /* Called by usb_device.c (from tud_task(), main loop context) for every OUT report. */
    void ConfigHid_OnReport(const uint8_t* report, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif /* CONFIG_HID_H_ */
