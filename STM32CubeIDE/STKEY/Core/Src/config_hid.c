/**
 ******************************************************************************
 * @file    config_hid.c
 * @brief   STKEY: configuration HID interface (Confiseur protocol)
 *
 * Reports are 32 bytes without report ID on a vendor-defined interface
 * (usage page 0xFF00). Commands and replies as on C4NDY_STK (Confiseur):
 *
 *   report[0]    report[1]  command                              reply
 *   0xF0 - 0xF3  0x00       read normal row 0 - 3, current layout  row
 *   0xF0 - 0xF3  0x01/0x09  write normal row, layout 1 / 2         -
 *   0xF0 - 0xF3  0x02/0x0A  write upper row                        -
 *   0xF0 - 0xF1  0x03/0x0B  write stick 0 (left) / 1 (right)       -
 *   0xF0 - 0xF2  0x04/0x0C  write LED colour normal/upper/shift    -
 *   0xF0         0x05/0x0D  write LED intensity                    -
 *   0xF0 - 0xF3  0x11/0x19  read normal row, layout 1 / 2          row
 *   0xF0 - 0xF1  0x06/0x0E  write stick 0 / 1, upper layer         -
 *   (0x12/0x1A upper, 0x13/0x1B stick, 0x14/0x1C LED colour,
 *    0x15/0x1D intensity, 0x16/0x1E stick upper: reads of the writes above)
 *   0xF5                    save all settings in Flash             [1]=0xF5 [2]=0x01
 *   0xF6                    restart (100ms later)                  [1]=0xF6 [2]=0x01
 *   0xF7         r, g, b    LED colour check (ignored, see below)  -
 *   0xF8         value      LED intensity of the current layout    -
 *   0xF9                    factory reset (defaults, saved)        [1]=0xF9 [2]=0x01
 *   0xFA         'U','F','2' restart into UF2 mode (100ms later)   [1]=0xFA [2]=0x01
 *   0xFB                    read the sticks (input test)           see below
 *   0xFC                    read the firmware version and reset    [1]=0xFC [2..3]=STKEY_FW_BCD, see below
 *   0xFD         0x00       read the encoder MIDI settings         [1]=0xFD, see below
 *   0xFD         0x01       write the encoder MIDI settings        -
 *   0xFE         0x00       read the stick boundary                [1]=0xFE [2]=0.5 deg units
 *   0xFE         0x01       write the stick boundary, [2]          -
 *
 * - Write payload: report[2 + 2 * col] = key code, report[3 + 2 * col] =
 *   modifier bits (M_*); LED colour report[2..4] = r, g, b; intensity
 *   report[2] = 0 - 255.
 * - Reply payload from byte 0: row = {code, modifiers} per column; LED
 *   colour = r, g, b; intensity = 0 - 255.
 * - 0x06 / 0x0E / 0x16 / 0x1E (STKEY only, firmware 0.9.6 and later): the
 *   upper layer of the sticks. Row replies do not name their command, so
 *   check the version (0xFC) first: earlier firmware does not answer them.
 * - Writes change the keymaps in RAM and take effect at once; 0xF5 saves
 *   them (plus the current layout and the LED values) in Flash.
 * - The encoder LEDs use the normal colour and the intensity of the
 *   current layout (encoder_midi.c); upper / shift colours are only stored.
 *   0xF7 (colour check) does nothing.
 * - With save 0xF5 failing, the reply is [1]=0xF5 [2]=0x00 (C4NDY_STK has
 *   no failure reply; Confiseur only checks [1]).
 * - 0xFA (STKEY only) is for the browser configurator: it writes
 *   BOOT_REQUEST_MAGIC to TAMP backup register 0 and restarts; the
 *   bootloader (STKEY_Boot) clears it and enters UF2 mode. report[1..3] must
 *   be 'U', 'F', '2'.
 * - 0xFB (STKEY only) is for the input test of the browser configurator.
 *   Reply: [1]=0xFB, [2] bit0 = rest position measured, [3] = current
 *   layout (0 / 1), then for the left and the right stick at [4] / [9]:
 *   x, y (int16 little endian, ADC counts from the rest position, right and
 *   up > 0, 0 until measured) and the direction (0 - 8, 4 = none; as
 *   g_stkey.stick_dir), then [14..21] the raw ADC values (uint16 little
 *   endian) of J1 X, J1 Y, J2 X, J2 Y. [22] bit n = ENC(n+1) on its right
 *   side (g_stkey.enc_side), [23..26] = low byte of g_enc.position of
 *   ENC1..4 (detents since start-up, wraps; the configurator shows which
 *   encoder was turned). Firmware 0.9.2 and earlier send 0 in [22..26].
 *   [27] bit0 = an Upper key is held (0 from firmware 0.9.3 and earlier).
 * - 0xFC (STKEY only): [2..3] = STKEY_FW_BCD, little endian (0x0091 = 0.9.1,
 *   the USB bcdDevice), [4] = g_stkey.reset_flags (STKEY_RESET_*, why the
 *   MCU last restarted), [5..8] = g_stkey.boot_count (uint32 little endian,
 *   starts since power-on). Firmware 0.9.1 sends 0 in [4..8].
 * - 0xFD (STKEY only): MIDI channel and Control Change numbers of the
 *   encoders (the same for both layouts). Payload of the write and of the
 *   read reply: [2] = channel 0 - 15 (= 1 - 16), [3..6] = CC numbers of
 *   ENC1..4 left, [7..10] = ENC1..4 right (0 - 127), [11] = Upper CC
 *   (bits 0 - 6 = number, bit 7 = off) and [12] = 0x01 (= [11] is valid).
 *   A write without [12] = 0x01 keeps the Upper CC (firmware 0.9.3 has no
 *   [11] / [12] and answers 0 there). [13..16] = output mode of ENC1..4
 *   left, [17..20] = ENC1..4 right (0 = absolute, 1 = relative binary
 *   offset, 2 = relative two's complement, 3 = relative sign and magnitude)
 *   and [21] = 0x01 (= [13..20] are valid); a write without it keeps the
 *   modes (firmware 0.9.4 and earlier answer 0 there). Takes effect at
 *   once; 0xF5 saves it.
 * - 0xFE (STKEY only, firmware 0.9.7 and later): the boundary between right /
 *   left and the diagonals of both sticks (stick_input.c), in 0.5 deg from
 *   horizontal: 20 - 90 (10 - 45 deg), 45 by default. Other values are
 *   ignored. Takes effect at once; 0xF5 saves it.
 * - Unknown commands, bad rows and short reports are ignored.
 *
 * Runs in tud_task() (main loop context), like Keyboard_Task(): no locking
 * is needed for the keymaps.
 ******************************************************************************
 */

#include "config_hid.h"

#include "encoder.h"

#include "keyboard.h"
#include "keymap.h"
#include "main.h"
#include "settings.h"
#include "stick_input.h"
#include "sticks.h"
#include "usb_device.h"

#include <string.h>

#define CMD_ROW_FIRST     0xF0U
#define CMD_SAVE          0xF5U
#define CMD_RESTART       0xF6U
#define CMD_LED_CHECK     0xF7U
#define CMD_INTENSITY     0xF8U
#define CMD_FACTORY_RESET 0xF9U
#define CMD_UF2_MODE      0xFAU
#define CMD_STICKS        0xFBU
#define CMD_VERSION       0xFCU
#define CMD_MIDI          0xFDU
#define CMD_STICK_ANGLE   0xFEU

#define STICK_ANGLE_READ  0x00U
#define STICK_ANGLE_WRITE 0x01U

#define MIDI_READ         0x00U
#define MIDI_WRITE        0x01U
#define MIDI_UPPER_VALID  0x01U /* [12] of 0xFD: [11] holds the Upper CC */
#define MIDI_MODE_VALID   0x01U /* [21] of 0xFD: [13..20] hold the output modes */

/* Same value and register as BOOT_REQUEST_MAGIC in STKEY_Boot/Core/Inc/boot_config.h */
#define BOOT_REQUEST_MAGIC 0x32465542UL /* "BUF2" */

#define SEL_READ_CURRENT  0x00U
#define SEL_LAYOUT2       0x08U /* added to the layout 1 selectors */
#define SEL_READ          0x10U /* added to the write selectors */
#define SEL_NORMAL        0x01U
#define SEL_UPPER         0x02U
#define SEL_STICK         0x03U
#define SEL_LED           0x04U
#define SEL_INTENSITY     0x05U
#define SEL_STICK_UPPER   0x06U

static void reply(const uint8_t data[USB_CONFIG_REPORT_SIZE])
{
    (void) USB_ConfigSend(data);
}

static void reply_status(uint8_t cmd, bool ok)
{
    uint8_t data[USB_CONFIG_REPORT_SIZE] = {0};
    data[1]                              = cmd;
    data[2]                              = ok ? 0x01U : 0x00U;
    reply(data);
}

static void put_u16(uint8_t* p, uint16_t value)
{
    p[0] = (uint8_t) (value & 0xFFU);
    p[1] = (uint8_t) (value >> 8);
}

/* 0xFB: positions, directions and raw values of both sticks. */
static void reply_sticks(void)
{
    uint8_t data[USB_CONFIG_REPORT_SIZE] = {0};
    data[1]                              = CMD_STICKS;
    data[2]                              = Sticks_CenterReady() ? 0x01U : 0x00U;
    data[3]                              = Keyboard_GetLayout();
    for (uint32_t i = 0; i < STICK_INPUT_COUNT; i++)
    {
        int16_t x;
        int16_t y;
        (void) StickInput_GetPosition(i, &x, &y);
        uint8_t* const p = &data[4U + (5U * i)];
        put_u16(&p[0], (uint16_t) x);
        put_u16(&p[2], (uint16_t) y);
        p[4] = StickInput_GetDirection(i);
    }
    for (uint32_t ch = 0; ch < (uint32_t) STICK_CHANNELS; ch++)
    {
        put_u16(&data[14U + (2U * ch)], Sticks_GetRaw((StickChannel) ch));
    }
    data[22] = (uint8_t) g_stkey.enc_side;
    for (uint32_t n = 0; n < ENCODER_COUNT; n++)
    {
        data[23U + n] = (uint8_t) g_enc.position[n];
    }
    data[27] = Keyboard_UpperHeld() ? 0x01U : 0x00U;
    reply(data);
}

/* 0xFD: MIDI channel and CC numbers of the encoders (settings.c). */
static void midi_command(const uint8_t* report)
{
    if (report[1] == MIDI_WRITE)
    {
        Settings_SetMidiChannel(report[2]);
        for (uint8_t n = 0; n < SETTINGS_ENCODERS; n++)
        {
            for (uint8_t s = 0; s < SETTINGS_ENC_SIDES; s++)
            {
                Settings_SetMidiCc(n, s, report[3U + (s * SETTINGS_ENCODERS) + n]);
            }
        }
        if (report[12] == MIDI_UPPER_VALID)
        {
            Settings_SetUpperCc(report[11]);
        }
        if (report[21] == MIDI_MODE_VALID)
        {
            for (uint8_t n = 0; n < SETTINGS_ENCODERS; n++)
            {
                for (uint8_t s = 0; s < SETTINGS_ENC_SIDES; s++)
                {
                    Settings_SetMidiMode(n, s, report[13U + (s * SETTINGS_ENCODERS) + n]);
                }
            }
        }
    }
    else if (report[1] == MIDI_READ)
    {
        uint8_t data[USB_CONFIG_REPORT_SIZE] = {0};
        data[1]                              = CMD_MIDI;
        data[2]                              = Settings_GetMidiChannel();
        for (uint8_t n = 0; n < SETTINGS_ENCODERS; n++)
        {
            for (uint8_t s = 0; s < SETTINGS_ENC_SIDES; s++)
            {
                data[3U + (s * SETTINGS_ENCODERS) + n] = Settings_GetMidiCc(n, s);
            }
        }
        data[11] = Settings_GetUpperCc();
        data[12] = MIDI_UPPER_VALID;
        for (uint8_t n = 0; n < SETTINGS_ENCODERS; n++)
        {
            for (uint8_t s = 0; s < SETTINGS_ENC_SIDES; s++)
            {
                data[13U + (s * SETTINGS_ENCODERS) + n] = Settings_GetMidiMode(n, s);
            }
        }
        data[21] = MIDI_MODE_VALID;
        reply(data);
    }
}

/* 0xFE: boundary between right / left and the diagonals (settings.c). */
static void stick_angle_command(const uint8_t* report)
{
    if (report[1] == STICK_ANGLE_WRITE)
    {
        Settings_SetStickBoundary(report[2]);
    }
    else if (report[1] == STICK_ANGLE_READ)
    {
        uint8_t data[USB_CONFIG_REPORT_SIZE] = {0};
        data[1]                              = CMD_STICK_ANGLE;
        data[2]                              = Settings_GetStickBoundary();
        reply(data);
    }
}

/*
 * Leave BOOT_REQUEST_MAGIC in TAMP backup register 0 for the bootloader. The
 * register keeps its value over the system reset (Keyboard_RequestReset).
 */
static void request_uf2_mode(void)
{
    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_RCC_RTCAPB_CLK_ENABLE();
    HAL_PWR_EnableBkUpAccess();
    (void) PWR->CR1; /* DBP set before the write */
    TAMP->BKP0R = BOOT_REQUEST_MAGIC;
    (void) TAMP->BKP0R;
    HAL_PWR_DisableBkUpAccess();
}

static void read_entries(const KeyEntry* entries, uint32_t count)
{
    uint8_t data[USB_CONFIG_REPORT_SIZE] = {0};
    for (uint32_t i = 0; i < count; i++)
    {
        data[2U * i]      = entries[i].code;
        data[2U * i + 1U] = entries[i].modifiers;
    }
    reply(data);
}

static void write_entries(KeyEntry* entries, uint32_t count, const uint8_t* payload)
{
    for (uint32_t i = 0; i < count; i++)
    {
        entries[i].code      = payload[2U * i];
        entries[i].modifiers = payload[2U * i + 1U];
    }
}

/* Selectors 0x01 - 0x06 / 0x09 - 0x0E (write) and 0x11 - 0x16 / 0x19 - 0x1E (read). */
static void layout_command(uint8_t row, uint8_t sel, const uint8_t* payload)
{
    bool const read      = (sel & SEL_READ) != 0U;
    uint8_t const layout = ((sel & SEL_LAYOUT2) != 0U) ? 1U : 0U;
    uint8_t data[USB_CONFIG_REPORT_SIZE] = {0};

    switch (sel & 0x07U)
    {
    case SEL_NORMAL:
        if (row < KEYMAP_ROWS)
        {
            if (read)
            {
                read_entries(g_keymap_normal[layout][row], KEYMAP_COLS);
            }
            else
            {
                write_entries(g_keymap_normal[layout][row], KEYMAP_COLS, payload);
            }
        }
        break;
    case SEL_UPPER:
        if (row < KEYMAP_ROWS)
        {
            if (read)
            {
                read_entries(g_keymap_upper[layout][row], KEYMAP_COLS);
            }
            else
            {
                write_entries(g_keymap_upper[layout][row], KEYMAP_COLS, payload);
            }
        }
        break;
    case SEL_STICK:
        if (row < KEYMAP_STICKS)
        {
            if (read)
            {
                read_entries(g_keymap_stick[layout][row], KEYMAP_STICK_DIRS);
            }
            else
            {
                write_entries(g_keymap_stick[layout][row], KEYMAP_STICK_DIRS, payload);
            }
        }
        break;
    case SEL_STICK_UPPER:
        if (row < KEYMAP_STICKS)
        {
            if (read)
            {
                read_entries(g_keymap_stick_upper[layout][row], KEYMAP_STICK_DIRS);
            }
            else
            {
                write_entries(g_keymap_stick_upper[layout][row], KEYMAP_STICK_DIRS, payload);
            }
        }
        break;
    case SEL_LED:
        if (row < SETTINGS_LED_COLORS)
        {
            if (read)
            {
                Settings_GetLedColor(layout, row, data);
                reply(data);
            }
            else
            {
                Settings_SetLedColor(layout, row, payload);
            }
        }
        break;
    case SEL_INTENSITY:
        if (row == 0U)
        {
            if (read)
            {
                data[0] = Settings_GetIntensity(layout);
                reply(data);
            }
            else
            {
                Settings_SetIntensity(layout, payload[0]);
            }
        }
        break;
    default:
        break;
    }
}

void ConfigHid_OnReport(const uint8_t* report, uint16_t len)
{
    g_stkey.config_reports++;
    if (len < USB_CONFIG_REPORT_SIZE)
    {
        return;
    }
    g_stkey.config_last_cmd = ((uint32_t) report[0] << 8) | report[1];

    uint8_t const cmd = report[0];

    if ((cmd >= CMD_ROW_FIRST) && (cmd <= 0xF3U))
    {
        uint8_t const row = (uint8_t) (cmd - CMD_ROW_FIRST);
        uint8_t const sel = report[1];

        if (sel == SEL_READ_CURRENT)
        {
            read_entries(g_keymap_normal[Keyboard_GetLayout()][row], KEYMAP_COLS);
        }
        else if (((sel & 0xE0U) == 0U) && ((sel & 0x07U) >= SEL_NORMAL) && ((sel & 0x07U) <= SEL_STICK_UPPER))
        {
            layout_command(row, sel, &report[2]);
        }
        return;
    }

    switch (cmd)
    {
    case CMD_SAVE:
        reply_status(CMD_SAVE, Settings_SaveAll());
        break;
    case CMD_RESTART:
        reply_status(CMD_RESTART, true);
        Keyboard_RequestReset();
        break;
    case CMD_LED_CHECK:
        break;
    case CMD_INTENSITY:
        Settings_SetIntensity(Keyboard_GetLayout(), report[1]);
        break;
    case CMD_FACTORY_RESET:
        reply_status(CMD_FACTORY_RESET, Settings_FactoryReset());
        break;
    case CMD_UF2_MODE:
        if ((report[1] == 'U') && (report[2] == 'F') && (report[3] == '2'))
        {
            request_uf2_mode();
            reply_status(CMD_UF2_MODE, true);
            Keyboard_RequestReset();
        }
        break;
    case CMD_STICKS:
        reply_sticks();
        break;
    case CMD_VERSION:
    {
        uint8_t data[USB_CONFIG_REPORT_SIZE] = {0};
        data[1]                              = CMD_VERSION;
        put_u16(&data[2], (uint16_t) STKEY_FW_BCD);
        data[4] = (uint8_t) g_stkey.reset_flags;
        put_u16(&data[5], (uint16_t) (g_stkey.boot_count & 0xFFFFU));
        put_u16(&data[7], (uint16_t) (g_stkey.boot_count >> 16));
        reply(data);
        break;
    }
    case CMD_MIDI:
        midi_command(report);
        break;
    case CMD_STICK_ANGLE:
        stick_angle_command(report);
        break;
    default:
        break;
    }
}
