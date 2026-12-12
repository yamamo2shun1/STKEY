/**
 ******************************************************************************
 * @file    stick_input.h
 * @brief   STKEY: stick position -> 9 directions (keymap stick table index)
 ******************************************************************************
 */

#ifndef STICK_INPUT_H_
#define STICK_INPUT_H_

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

#define STICK_INPUT_COUNT 2U /* 0 = left (J1), 1 = right (J2) */

/*
 * Direction = keymap stick table index:
 *   0 up-left    1 up      2 up-right
 *   3 left       4 none    5 right
 *   6 down-left  7 down    8 down-right
 */
#define STICK_DIR_NONE    4U

    /* Call from the main loop after Sticks_Task(): updates the directions every 1ms. */
    void StickInput_Task(void);

    /* Current (debounced) direction of stick 0 / 1. */
    uint8_t StickInput_GetDirection(uint32_t stick);

    /* Latest position of stick 0 / 1 from its rest position, in ADC counts
     * (right and up > 0). false (x = y = 0) until the rest position is measured. */
    bool StickInput_GetPosition(uint32_t stick, int16_t* x, int16_t* y);

#ifdef __cplusplus
}
#endif

#endif /* STICK_INPUT_H_ */
