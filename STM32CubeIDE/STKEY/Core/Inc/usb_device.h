/**
 ******************************************************************************
 * @file    usb_device.h
 * @brief   STKEY: USB (TinyUSB) keyboard + configuration HID + MIDI
 ******************************************************************************
 */

#ifndef USB_DEVICE_H_
#define USB_DEVICE_H_

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

/* HID instances (same order as the HID interfaces in usb_descriptors.c) */
#define USB_HID_INSTANCE_KEYBOARD 0U
#define USB_HID_INSTANCE_CONFIG   1U

/* Configuration HID report size (IN and OUT), as on C4NDY_STK for Confiseur */
#define USB_CONFIG_REPORT_SIZE    32U

    /* HSI48 + CRS (USB SOF) as the 48MHz USB clock, then start TinyUSB. */
    bool USB_Init(void);

    /* Call from the main loop: runs tud_task(). */
    void USB_Task(void);

    /* Keyboard (boot protocol, 6 keys). True when the report was queued. */
    bool USB_KeyboardReady(void);
    bool USB_KeyboardSend(uint8_t modifier, const uint8_t keycodes[6]);

    /* Bus suspended by the host; USB_RemoteWakeup() asks the host to resume (if it allowed it). */
    bool USB_Suspended(void);
    void USB_RemoteWakeup(void);

    /* Configuration HID: send one 32-byte IN report. True when it was queued. */
    bool USB_ConfigSend(const uint8_t report[USB_CONFIG_REPORT_SIZE]);

    /* Queue one 3-byte channel voice message (Note On/Off, CC, ...) on MIDI cable 0. */
    bool USB_MidiSend(uint8_t status, uint8_t data1, uint8_t data2);

#ifdef __cplusplus
}
#endif

#endif /* USB_DEVICE_H_ */
