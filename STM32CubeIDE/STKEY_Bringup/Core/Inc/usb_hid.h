/**
 ******************************************************************************
 * @file    usb_hid.h
 * @brief   STKEY bring-up: USB (TinyUSB) HID keyboard
 ******************************************************************************
 */

#ifndef USB_HID_H_
#define USB_HID_H_

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>

    /* HSI48 + CRS (USB SOF) as the 48MHz USB clock, then start TinyUSB. */
    bool USB_Init(void);

    /* Call from the main loop: runs tud_task() and the USER_SW key test. */
    void USB_Task(void);

#ifdef __cplusplus
}
#endif

#endif /* USB_HID_H_ */
