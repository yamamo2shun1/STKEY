/**
 ******************************************************************************
 * @file    keymap.h
 * @brief   STKEY: key codes and keymap tables (C4NDY STK / Confiseur format)
 *
 * Every key is 2 bytes, { key code, modifier bits }, as on C4NDY_STK, so
 * the same TOML layouts and Confiseur commands can be used:
 * - 2 layouts, switched with KC_LAYOUT
 * - per layout: normal and upper layer (4 rows x 10 columns, row 0 = top,
 *   column 0 = left), and normal and upper layer of 2 sticks x 9 directions
 *   (3 x 3, index 4 = center). The upper layer of the sticks is STKEY only.
 ******************************************************************************
 */

#ifndef KEYMAP_H_
#define KEYMAP_H_

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdint.h>

#define KEYMAP_LAYOUTS    2U
#define KEYMAP_ROWS       4U
#define KEYMAP_COLS       10U
#define KEYMAP_STICKS     2U
#define KEYMAP_STICK_DIRS 9U

/* USB HID usage IDs (keyboard page), same names and values as C4NDY_STK */
#define KC_A        0x04U
#define KC_B        0x05U
#define KC_C        0x06U
#define KC_D        0x07U
#define KC_E        0x08U
#define KC_F        0x09U
#define KC_G        0x0AU
#define KC_H        0x0BU
#define KC_I        0x0CU
#define KC_J        0x0DU
#define KC_K        0x0EU
#define KC_L        0x0FU
#define KC_M        0x10U
#define KC_N        0x11U
#define KC_O        0x12U
#define KC_P        0x13U
#define KC_Q        0x14U
#define KC_R        0x15U
#define KC_S        0x16U
#define KC_T        0x17U
#define KC_U        0x18U
#define KC_V        0x19U
#define KC_W        0x1AU
#define KC_X        0x1BU
#define KC_Y        0x1CU
#define KC_Z        0x1DU
#define KC_1        0x1EU
#define KC_2        0x1FU
#define KC_3        0x20U
#define KC_4        0x21U
#define KC_5        0x22U
#define KC_6        0x23U
#define KC_7        0x24U
#define KC_8        0x25U
#define KC_9        0x26U
#define KC_0        0x27U
#define KC_ENTER    0x28U
#define KC_ESC      0x29U
#define KC_BS       0x2AU
#define KC_TAB      0x2BU
#define KC_SPACE    0x2CU
#define KC_MINUS    0x2DU /* -_ */
#define KC_EQUAL    0x2EU /* =+ */
#define KC_LSB      0x2FU /* [{ */
#define KC_RSB      0x30U /* ]} */
#define KC_BSLASH   0x31U /* \| */
#define KC_SC       0x33U /* ;: */
#define KC_APS      0x34U /* '" */
#define KC_GA       0x35U /* `~ */
#define KC_COMMA    0x36U
#define KC_PERIOD   0x37U
#define KC_SLASH    0x38U
#define KC_CAPSLOCK 0x39U
#define KC_DELETE   0x4CU
#define KC_RIGHT    0x4FU
#define KC_LEFT     0x50U
#define KC_DOWN     0x51U
#define KC_UP       0x52U
#define KC_LCONTROL 0xE0U /* 0xE0 .. 0xE7: modifier keys, bit (code - 0xE0) of the modifier byte */
#define KC_LSHIFT   0xE1U
#define KC_LALT     0xE2U
#define KC_LGUI     0xE3U
#define KC_RCONTROL 0xE4U
#define KC_RSHIFT   0xE5U
#define KC_RALT     0xE6U
#define KC_RGUI     0xE7U

/* Function codes (C4NDY_STK values) */
#define KC_RESET    0xF7U /* restart the keyboard (on release) */
#define KC_UPPER    0xFCU /* upper layer while held */
#define KC_LAYOUT   0xFEU /* switch between layout 1 and 2 */
#define KC_NULL     0xFFU /* nothing (the modifier bits still apply) */
/*
 * Other C4NDY_STK function codes (mouse 0xF0 - 0xF2, audio 0xF8 - 0xFB,
 * 0xFD) do nothing on STKEY.
 */

/* Modifier bits (second byte of an entry) */
#define M_NO 0x00U
#define M_LC 0x01U /* Left Control */
#define M_LS 0x02U /* Left Shift */
#define M_LA 0x04U /* Left Alt */
#define M_LG 0x08U /* Left GUI (Win / Command) */
#define M_RC 0x10U /* Right Control */
#define M_RS 0x20U /* Right Shift */
#define M_RA 0x40U /* Right Alt */
#define M_RG 0x80U /* Right GUI */

    typedef struct
    {
        uint8_t code;
        uint8_t modifiers;
    } KeyEntry;

    /* Current tables (RAM): the defaults now, later loaded from Flash and changed over the configuration HID. */
    extern KeyEntry g_keymap_normal[KEYMAP_LAYOUTS][KEYMAP_ROWS][KEYMAP_COLS];
    extern KeyEntry g_keymap_upper[KEYMAP_LAYOUTS][KEYMAP_ROWS][KEYMAP_COLS];
    extern KeyEntry g_keymap_stick[KEYMAP_LAYOUTS][KEYMAP_STICKS][KEYMAP_STICK_DIRS];
    extern KeyEntry g_keymap_stick_upper[KEYMAP_LAYOUTS][KEYMAP_STICKS][KEYMAP_STICK_DIRS];

    /* Copy the default tables into the current tables. */
    void Keymap_LoadDefaults(void);

#ifdef __cplusplus
}
#endif

#endif /* KEYMAP_H_ */
