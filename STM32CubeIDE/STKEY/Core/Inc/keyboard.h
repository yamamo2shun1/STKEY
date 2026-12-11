/**
 ******************************************************************************
 * @file    keyboard.h
 * @brief   STKEY: key matrix -> USB HID keyboard reports
 ******************************************************************************
 */

#ifndef KEYBOARD_H_
#define KEYBOARD_H_

#ifdef __cplusplus
extern "C"
{
#endif

    /* Call from the main loop after Keyscan_Task(): sends a report when the keys change. */
    void Keyboard_Task(void);

#ifdef __cplusplus
}
#endif

#endif /* KEYBOARD_H_ */
