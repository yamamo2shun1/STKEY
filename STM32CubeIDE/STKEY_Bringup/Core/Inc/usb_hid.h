/**
 ******************************************************************************
 * @file    usb_hid.h
 * @brief   STKEY bring-up: USB (TinyUSB) HID keyboard + MIDI
 ******************************************************************************
 */

#ifndef USB_HID_H_
#define USB_HID_H_

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

    /* HSI48 + CRS (USB SOF) as the 48MHz USB clock, then start TinyUSB. */
    bool USB_Init(void);

    /* Call from the main loop: runs tud_task() and the USER_SW key test. */
    void USB_Task(void);

    /* Queue one 3-byte channel voice message (Note On/Off, CC, ...) on MIDI cable 0. */
    bool USB_MidiSend(uint8_t status, uint8_t data1, uint8_t data2);

#ifdef __cplusplus
}
#endif

#endif /* USB_HID_H_ */
