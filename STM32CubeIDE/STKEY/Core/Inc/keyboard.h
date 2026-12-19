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

#include <stdbool.h>
#include <stdint.h>

    /* Load the settings from Flash (defaults if none were saved). */
    void Keyboard_Init(void);

    /* Call from the main loop after Keyscan_Task(): applies the keymap and sends a report when it changes. */
    void Keyboard_Task(void);

    /* Current layout: 0 = layout 1, 1 = layout 2. */
    uint8_t Keyboard_GetLayout(void);
    void Keyboard_SetLayout(uint8_t new_layout);

    /* An Upper key is held (the upper layer is active). */
    bool Keyboard_UpperHeld(void);

    /* Restart the MCU RESET_DELAY_MS (100ms) later, from Keyboard_Task(). */
    void Keyboard_RequestReset(void);

#ifdef __cplusplus
}
#endif

#endif /* KEYBOARD_H_ */
