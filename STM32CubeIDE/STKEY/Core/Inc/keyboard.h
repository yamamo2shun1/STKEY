/**
 ******************************************************************************
 * @file    keyboard.h
 * @brief   STKEY: keymap, layers and USB HID keyboard reports
 ******************************************************************************
 */

#ifndef KEYBOARD_H_
#define KEYBOARD_H_

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>

    /* Load the default keymaps and start with layout 1. */
    void Keyboard_Init(void);

    /* Call from the main loop after Keyscan_Task(): applies the keymap and sends a report when it changes. */
    void Keyboard_Task(void);

    /* Current layout: 0 = layout 1, 1 = layout 2. */
    uint8_t Keyboard_GetLayout(void);

#ifdef __cplusplus
}
#endif

#endif /* KEYBOARD_H_ */
