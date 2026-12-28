/**
 ******************************************************************************
 * @file    settings.h
 * @brief   STKEY: settings in internal Flash (keymaps, layout, LED values, MIDI, sticks)
 ******************************************************************************
 */

#ifndef SETTINGS_H_
#define SETTINGS_H_

#ifdef __cplusplus
extern "C"
{
#endif

#include "keymap.h"

#include <stdbool.h>
#include <stdint.h>

/* LED values: the encoder LEDs use the normal colour and the intensity of the current layout (encoder_midi.c) */
#define SETTINGS_LED_NORMAL 0U
#define SETTINGS_LED_UPPER  1U
#define SETTINGS_LED_SHIFT  2U
#define SETTINGS_LED_COLORS 3U

/* MIDI of the encoders (encoder_midi.c), the same for both layouts */
#define SETTINGS_ENCODERS   4U
#define SETTINGS_ENC_SIDES  2U /* 0 = left, 1 = right */

/* Output mode per encoder and side: absolute value, or the detents of the last millisecond (+-63) as a relative value */
#define SETTINGS_MIDI_ABSOLUTE      0U /* 0 - 127, kept per side */
#define SETTINGS_MIDI_REL_OFFSET    1U /* binary offset: 64 + n (+1 = 65, -1 = 63) */
#define SETTINGS_MIDI_REL_TWOS      2U /* two's complement: +1 = 1, -1 = 127 */
#define SETTINGS_MIDI_REL_SIGN      3U /* sign and magnitude: +1 = 1, -1 = 65 */
#define SETTINGS_MIDI_MODES         4U

/* Upper CC (encoder_midi.c): 127 while an Upper key is held, 0 when released, on the MIDI channel above.
 * Bits 0 - 6 = CC number; SETTINGS_UPPER_CC_OFF set = not sent (the number is kept). */
#define SETTINGS_UPPER_CC_OFF     0x80U
#define SETTINGS_UPPER_CC_DEFAULT 80U /* General Purpose Controller 5 (on / off switch) */

/* Boundary between right / left and the diagonals of both sticks (stick_input.c), in 0.5 deg from horizontal */
#define SETTINGS_STICK_BOUNDARY_MIN     20U /* 10 deg */
#define SETTINGS_STICK_BOUNDARY_MAX     90U /* 45 deg */
#define SETTINGS_STICK_BOUNDARY_DEFAULT 45U /* 22.5 deg */

    /* Load the newest valid record from Flash into the keymaps / layout / LED values / MIDI (defaults if none). */
    void Settings_Init(void);

    /* Save the current keymaps, layout, LED values and MIDI. Takes up to ~200ms when the area has to be erased. */
    bool Settings_SaveAll(void);

    /* Save only the layout: the keymaps and LED values of the last save are kept (unsaved changes are not stored). */
    bool Settings_SaveLayout(uint8_t layout);

    /* Defaults into the current values, then save them. */
    bool Settings_FactoryReset(void);

    /* LED values: layout 0 / 1, colour SETTINGS_LED_*, rgb[3]; intensity 0 .. 255 */
    void Settings_GetLedColor(uint8_t layout, uint8_t color, uint8_t rgb[3]);
    void Settings_SetLedColor(uint8_t layout, uint8_t color, const uint8_t rgb[3]);
    uint8_t Settings_GetIntensity(uint8_t layout);
    void Settings_SetIntensity(uint8_t layout, uint8_t value);

    /* MIDI channel 0 - 15 (= channel 1 - 16) and Control Change number 0 - 127 per encoder and side */
    uint8_t Settings_GetMidiChannel(void);
    void Settings_SetMidiChannel(uint8_t channel);
    uint8_t Settings_GetMidiCc(uint8_t encoder, uint8_t side);
    void Settings_SetMidiCc(uint8_t encoder, uint8_t side, uint8_t cc);
    uint8_t Settings_GetUpperCc(void);
    void Settings_SetUpperCc(uint8_t value);
    /* SETTINGS_MIDI_* per encoder and side (other values are ignored) */
    uint8_t Settings_GetMidiMode(uint8_t encoder, uint8_t side);
    void Settings_SetMidiMode(uint8_t encoder, uint8_t side, uint8_t mode);

    /* SETTINGS_STICK_BOUNDARY_MIN - _MAX (other values are ignored), the same for both sticks and layouts */
    uint8_t Settings_GetStickBoundary(void);
    void Settings_SetStickBoundary(uint8_t half_degrees);

#ifdef __cplusplus
}
#endif

#endif /* SETTINGS_H_ */
