/**
 ******************************************************************************
 * @file    keyboard.c
 * @brief   STKEY: key matrix -> USB HID keyboard reports
 *
 * Skeleton: one fixed layer with the position map of the bring-up firmware
 * (US layout positions: 1..0 / q..p / a..; / z x c v - - m , . /), boot
 * protocol report with up to 6 keys. Keymap, layers and modifiers are
 * implemented in the next step.
 ******************************************************************************
 */

#include "keyboard.h"

#include "keyscan.h"
#include "main.h"
#include "tusb.h"
#include "usb_device.h"

#include <string.h>

/* Row 1 = top, column 1 = left (SW1 = top left). Row 4 columns 5 / 6 have no switch. */
static uint8_t const default_keymap[KEYSCAN_ROWS][KEYSCAN_COLS] = {
    {HID_KEY_1, HID_KEY_2, HID_KEY_3, HID_KEY_4, HID_KEY_5, HID_KEY_6, HID_KEY_7, HID_KEY_8, HID_KEY_9, HID_KEY_0},
    {HID_KEY_Q, HID_KEY_W, HID_KEY_E, HID_KEY_R, HID_KEY_T, HID_KEY_Y, HID_KEY_U, HID_KEY_I, HID_KEY_O, HID_KEY_P},
    {HID_KEY_A, HID_KEY_S, HID_KEY_D, HID_KEY_F, HID_KEY_G, HID_KEY_H, HID_KEY_J, HID_KEY_K, HID_KEY_L, HID_KEY_SEMICOLON},
    {HID_KEY_Z, HID_KEY_X, HID_KEY_C, HID_KEY_V, HID_KEY_NONE, HID_KEY_NONE, HID_KEY_M, HID_KEY_COMMA, HID_KEY_PERIOD, HID_KEY_SLASH},
};

static uint8_t sent_keycodes[6];

/* Build a 6-key report from the debounced matrix. Returns the number of pressed keys. */
static uint32_t build_keycodes(uint8_t keycode[6])
{
    uint32_t pressed = 0U;
    memset(keycode, 0, 6);

    for (uint32_t row = 0; row < KEYSCAN_ROWS; row++)
    {
        uint16_t const keys = Keyscan_GetRow(row);
        for (uint32_t col = 0; col < KEYSCAN_COLS; col++)
        {
            if (((keys & (1U << col)) != 0U) && (default_keymap[row][col] != HID_KEY_NONE))
            {
                if (pressed < 6U)
                {
                    keycode[pressed] = default_keymap[row][col];
                }
                pressed++;
            }
        }
    }
    return pressed;
}

void Keyboard_Task(void)
{
    static uint32_t last_ms = 0U;
    uint32_t const now      = HAL_GetTick();
    if (now == last_ms)
    {
        return;
    }
    last_ms = now;

    uint8_t keycode[6];
    uint32_t const pressed = build_keycodes(keycode);

    if ((pressed > 0U) && USB_Suspended())
    {
        /* Host enabled remote wakeup: request resume, report after resume. */
        USB_RemoteWakeup();
        return;
    }

    if ((memcmp(keycode, sent_keycodes, sizeof(sent_keycodes)) == 0) || !USB_KeyboardReady())
    {
        return;
    }

    if (USB_KeyboardSend(0U, keycode))
    {
        memcpy(sent_keycodes, keycode, sizeof(sent_keycodes));
        if (pressed > 0U)
        {
            g_stkey.keys_sent++;
        }
    }
}
