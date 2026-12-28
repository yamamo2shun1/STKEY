/**
 ******************************************************************************
 * @file    keyboard.c
 * @brief   STKEY: keymap, layers and USB HID keyboard reports
 *
 * Keymap format and function keys as on C4NDY_STK (see keymap.h):
 * - A key looks up the normal layer of the current layout; while an Upper
 *   key is held, the upper layer. A key whose normal entry is KC_UPPER is
 *   always an Upper key.
 * - The entry is taken when the key goes down and kept until it goes up, so
 *   releasing Upper or switching the layout while keys are held does not
 *   leave keys stuck or release them early. (C4NDY_STK clears all keys
 *   when Upper is released.)
 * - Sticks (stick_input.c): each of the 9 directions of a stick is a key
 *   with its entries in the normal and upper stick tables of the current
 *   layout, chosen as for the keys above. Moving to another direction
 *   releases the old one first.
 * - KC_LAYOUT switches layout 1 / 2 when pressed and saves the layout in
 *   Flash (settings.c), so the keyboard starts with it. KC_RESET restarts the
 *   keyboard 100ms after it is released.
 * - The modifier byte is the OR of the modifier bits of all held entries
 *   and of the held modifier keys (0xE0 - 0xE7). Other codes 0x04 - 0xDF go
 *   into the 6 key slots; with more than 6 keys every slot is
 *   ErrorRollOver (0x01), as the boot keyboard protocol requires.
 ******************************************************************************
 */

#include "keyboard.h"

#include "keymap.h"
#include "keyscan.h"
#include "main.h"
#include "settings.h"
#include "stick_input.h"
#include "usb_device.h"

#include <stdbool.h>
#include <string.h>

/* Key sources: matrix positions (row * 10 + col), then stick directions (stick * 9 + direction) */
#define MATRIX_SOURCES     (KEYMAP_ROWS * KEYMAP_COLS)
#define STICK_SOURCE(s, d) (MATRIX_SOURCES + ((s) * KEYMAP_STICK_DIRS) + (d))
#define KEY_SOURCES        (MATRIX_SOURCES + (KEYMAP_STICKS * KEYMAP_STICK_DIRS))
#define REPORT_KEYS        6U
#define HID_ERROR_ROLLOVER 0x01U
#define RESET_DELAY_MS     100U

typedef struct
{
    uint8_t modifiers;
    uint8_t keys[REPORT_KEYS];
} KeyboardReport;

typedef struct
{
    KeyEntry entry; /* taken when the key went down */
    bool down;
} HeldKey;

static HeldKey held[KEY_SOURCES];
static uint16_t prev_rows[KEYMAP_ROWS];
static uint8_t prev_dir[KEYMAP_STICKS] = {STICK_DIR_NONE, STICK_DIR_NONE};
static uint8_t layout;
static uint32_t upper_holders; /* held keys whose entry is KC_UPPER */

static KeyboardReport sent;
static bool reset_pending;
static uint32_t reset_ms;
static bool layout_changed; /* KC_LAYOUT pressed: save the layout from Keyboard_Task() */

static bool is_modifier_key(uint8_t code)
{
    return (code >= KC_LCONTROL) && (code <= KC_RGUI);
}

/* Codes that go into the key slots (keyboard page usages, no error codes / modifiers / function codes). */
static bool is_report_key(uint8_t code)
{
    return (code >= 0x04U) && (code < KC_LCONTROL);
}

static void key_down(uint32_t source, KeyEntry normal, KeyEntry upper)
{
    KeyEntry const entry = ((normal.code != KC_UPPER) && (upper_holders > 0U)) ? upper : normal;

    held[source].entry = entry;
    held[source].down  = true;

    switch (entry.code)
    {
    case KC_UPPER:
        upper_holders++;
        break;
    case KC_LAYOUT:
        layout         = (uint8_t) ((layout + 1U) % KEYMAP_LAYOUTS);
        layout_changed = true;
        break;
    default:
        break;
    }

    if (USB_Suspended())
    {
        /* Host enabled remote wakeup: request resume, the report follows after resume. */
        USB_RemoteWakeup();
    }
}

static void key_up(uint32_t source)
{
    if (!held[source].down)
    {
        return;
    }
    held[source].down = false;

    switch (held[source].entry.code)
    {
    case KC_UPPER:
        if (upper_holders > 0U)
        {
            upper_holders--;
        }
        break;
    case KC_RESET:
        reset_pending = true;
        reset_ms      = HAL_GetTick();
        break;
    default:
        break;
    }
}

static void scan_matrix(void)
{
    for (uint32_t row = 0; row < KEYMAP_ROWS; row++)
    {
        uint16_t const keys    = Keyscan_GetRow(row);
        uint16_t const changed = (uint16_t) (keys ^ prev_rows[row]);
        if (changed == 0U)
        {
            continue;
        }
        prev_rows[row] = keys;

        for (uint32_t col = 0; col < KEYMAP_COLS; col++)
        {
            uint16_t const bit = (uint16_t) (1U << col);
            if ((changed & bit) == 0U)
            {
                continue;
            }

            uint32_t const source = row * KEYMAP_COLS + col;
            if ((keys & bit) != 0U)
            {
                key_down(source, g_keymap_normal[layout][row][col], g_keymap_upper[layout][row][col]);
            }
            else
            {
                key_up(source);
            }
        }
    }
}

static void scan_sticks(void)
{
    for (uint32_t s = 0; s < KEYMAP_STICKS; s++)
    {
        uint8_t const dir = StickInput_GetDirection(s);
        if (dir == prev_dir[s])
        {
            continue;
        }
        if (prev_dir[s] != STICK_DIR_NONE)
        {
            key_up(STICK_SOURCE(s, prev_dir[s]));
        }
        if (dir != STICK_DIR_NONE)
        {
            key_down(STICK_SOURCE(s, dir), g_keymap_stick[layout][s][dir], g_keymap_stick_upper[layout][s][dir]);
        }
        prev_dir[s] = dir;
    }
}

static void build_report(KeyboardReport* report)
{
    uint32_t count = 0U;
    memset(report, 0, sizeof(*report));

    for (uint32_t i = 0; i < KEY_SOURCES; i++)
    {
        if (!held[i].down)
        {
            continue;
        }
        KeyEntry const entry = held[i].entry;

        report->modifiers |= entry.modifiers;
        if (is_modifier_key(entry.code))
        {
            report->modifiers |= (uint8_t) (1U << (entry.code - KC_LCONTROL));
        }
        else if (is_report_key(entry.code))
        {
            bool duplicate = false;
            for (uint32_t k = 0; (k < count) && (k < REPORT_KEYS); k++)
            {
                duplicate = duplicate || (report->keys[k] == entry.code);
            }
            if (!duplicate)
            {
                if (count < REPORT_KEYS)
                {
                    report->keys[count] = entry.code;
                }
                count++;
            }
        }
    }

    if (count > REPORT_KEYS)
    {
        memset(report->keys, HID_ERROR_ROLLOVER, sizeof(report->keys));
    }
}

void Keyboard_Init(void)
{
    Settings_Init();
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

    if (reset_pending && ((now - reset_ms) >= RESET_DELAY_MS))
    {
        NVIC_SystemReset();
    }

    scan_matrix();
    scan_sticks();
    g_stkey.keymap_layout = layout;

    if (layout_changed)
    {
        layout_changed = false;
        (void) Settings_SaveLayout(layout);
    }
    g_stkey.upper_holders = upper_holders;

    KeyboardReport report;
    build_report(&report);

    if ((memcmp(&report, &sent, sizeof(report)) == 0) || USB_Suspended() || !USB_KeyboardReady())
    {
        return;
    }

    if (USB_KeyboardSend(report.modifiers, report.keys))
    {
        sent = report;
        if ((report.modifiers != 0U) || (report.keys[0] != 0U))
        {
            g_stkey.keys_sent++;
        }
    }
}

uint8_t Keyboard_GetLayout(void)
{
    return layout;
}

void Keyboard_SetLayout(uint8_t new_layout)
{
    if (new_layout < KEYMAP_LAYOUTS)
    {
        layout = new_layout;
    }
}

void Keyboard_RequestReset(void)
{
    reset_pending = true;
    reset_ms      = HAL_GetTick();
}

bool Keyboard_UpperHeld(void)
{
    return upper_holders > 0U;
}
