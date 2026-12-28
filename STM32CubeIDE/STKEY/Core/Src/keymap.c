/**
 ******************************************************************************
 * @file    keymap.c
 * @brief   STKEY: default keymaps
 *
 * Taken from the C4NDY_STK defaults (layout 1 = QWERTY, layout 2 = the
 * alternative layout), with these changes for STKEY:
 * - Row 4 has switches in columns 1 - 4 and 7 - 10 (none in 5 / 6):
 *   Upper, GUI, Alt, Ctrl, -, -, Left, Down, Up, Right.
 *   (STK: -, GUI, Alt, -, Ctrl, -, Left, Down, Up, Right)
 * - Mouse and audio keys of the STK upper layer are left empty.
 * - Left stick: up = Tab, right = Upper (STK: up = Upper, right = Tab).
 * - Right stick: up = Esc, down = Right Ctrl, left = Right Shift, right = Space
 *   (STK: up = Right Shift, down = Esc, left = Delete, right = Space).
 * - The upper layer of the sticks (not on STK) starts as a copy of the normal
 *   one, so the sticks send the same keys with Upper held until it is changed.
 ******************************************************************************
 */

#include "keymap.h"

#include <string.h>

#define K(code)       {(code), M_NO}
#define __            {KC_NULL, M_NO}

/* clang-format off */
static const KeyEntry default_normal[KEYMAP_LAYOUTS][KEYMAP_ROWS][KEYMAP_COLS] = {
    {
        {K(KC_Q), K(KC_W), K(KC_E), K(KC_R), K(KC_T), K(KC_Y), K(KC_U), K(KC_I), K(KC_O), K(KC_P)},
        {K(KC_A), K(KC_S), K(KC_D), K(KC_F), K(KC_G), K(KC_H), K(KC_J), K(KC_K), K(KC_L), K(KC_SC)},
        {K(KC_Z), K(KC_X), K(KC_C), K(KC_V), K(KC_B), K(KC_N), K(KC_M), K(KC_COMMA), K(KC_PERIOD), K(KC_SLASH)},
        {K(KC_UPPER), K(KC_LGUI), K(KC_LALT), K(KC_LCONTROL), __, __, K(KC_LEFT), K(KC_DOWN), K(KC_UP), K(KC_RIGHT)},
    },
    {
        {K(KC_APS), K(KC_COMMA), K(KC_O), K(KC_U), K(KC_Y), K(KC_F), K(KC_G), K(KC_C), K(KC_R), K(KC_L)},
        {K(KC_P), K(KC_I), K(KC_E), K(KC_A), K(KC_PERIOD), K(KC_D), K(KC_S), K(KC_T), K(KC_H), K(KC_Z)},
        {K(KC_J), K(KC_Q), K(KC_SC), K(KC_K), K(KC_X), K(KC_B), K(KC_M), K(KC_W), K(KC_N), K(KC_V)},
        {K(KC_UPPER), K(KC_LGUI), K(KC_LALT), K(KC_LCONTROL), __, __, K(KC_LEFT), K(KC_DOWN), K(KC_UP), K(KC_RIGHT)},
    },
};

static const KeyEntry default_upper[KEYMAP_LAYOUTS][KEYMAP_ROWS][KEYMAP_COLS] = {
    {
        {K(KC_1), K(KC_2), K(KC_3), K(KC_4), K(KC_5), K(KC_6), K(KC_7), K(KC_8), K(KC_9), K(KC_0)},
        {K(KC_APS), K(KC_GA), __, K(KC_LGUI), __, __, K(KC_LSB), K(KC_RSB), K(KC_MINUS), K(KC_EQUAL)},
        {__, K(KC_CAPSLOCK), __, __, __, __, __, K(KC_COMMA), K(KC_PERIOD), K(KC_BSLASH)},
        {__, __, K(KC_LAYOUT), K(KC_LCONTROL), __, __, __, __, __, K(KC_RESET)},
    },
    {
        {K(KC_1), K(KC_2), K(KC_3), K(KC_4), K(KC_5), K(KC_6), K(KC_7), K(KC_8), K(KC_9), K(KC_0)},
        {K(KC_APS), K(KC_COMMA), __, K(KC_LGUI), K(KC_PERIOD), __, K(KC_LSB), K(KC_RSB), K(KC_SLASH), K(KC_MINUS)},
        {__, K(KC_CAPSLOCK), __, __, __, __, K(KC_EQUAL), __, __, K(KC_BSLASH)},
        {__, __, K(KC_LAYOUT), K(KC_LCONTROL), __, __, __, __, __, K(KC_RESET)},
    },
};

/* 3 x 3 per stick: up-left, up, up-right / left, center, right / down-left, down, down-right */
static const KeyEntry default_stick[KEYMAP_LAYOUTS][KEYMAP_STICKS][KEYMAP_STICK_DIRS] = {
    {
        {__, K(KC_TAB), __, K(KC_BS), __, K(KC_UPPER), __, K(KC_ENTER), __},        /* left stick */
        {__, K(KC_ESC), __, K(KC_RSHIFT), __, K(KC_SPACE), __, K(KC_RCONTROL), __}, /* right stick */
    },
    {
        {__, K(KC_TAB), __, K(KC_BS), __, K(KC_UPPER), __, K(KC_ENTER), __},
        {__, K(KC_ESC), __, K(KC_RSHIFT), __, K(KC_SPACE), __, K(KC_RCONTROL), __},
    },
};
/* clang-format on */

KeyEntry g_keymap_normal[KEYMAP_LAYOUTS][KEYMAP_ROWS][KEYMAP_COLS];
KeyEntry g_keymap_upper[KEYMAP_LAYOUTS][KEYMAP_ROWS][KEYMAP_COLS];
KeyEntry g_keymap_stick[KEYMAP_LAYOUTS][KEYMAP_STICKS][KEYMAP_STICK_DIRS];
KeyEntry g_keymap_stick_upper[KEYMAP_LAYOUTS][KEYMAP_STICKS][KEYMAP_STICK_DIRS];

void Keymap_LoadDefaults(void)
{
    memcpy(g_keymap_normal, default_normal, sizeof(g_keymap_normal));
    memcpy(g_keymap_upper, default_upper, sizeof(g_keymap_upper));
    memcpy(g_keymap_stick, default_stick, sizeof(g_keymap_stick));
    memcpy(g_keymap_stick_upper, default_stick, sizeof(g_keymap_stick_upper));
}
