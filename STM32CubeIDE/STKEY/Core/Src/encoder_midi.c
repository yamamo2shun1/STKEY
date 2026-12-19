/**
 ******************************************************************************
 * @file    encoder_midi.c
 * @brief   STKEY: encoders -> MIDI Control Change, RGB LEDs below the encoders
 *
 * Each encoder has two LEDs below it (left / right, rgb_led.h) and two
 * Control Change numbers, one per side. The numbers and the MIDI channel
 * (one for all encoders) are settings (settings.c, config_hid.c 0xFD);
 * the defaults are:
 *   left  side: ENC1..4 = CC16..19
 *   right side: ENC1..4 = CC20..23      (MIDI channel 1)
 * - The LED of the selected side is lit, the other one is off. All
 *   encoders start on the left side; each push of an encoder switches its
 *   side (not saved).
 * - Each detent changes the value of the selected side by 1 (clockwise
 *   up), limited to 0..127, and sends it as Control Change. The values
 *   start at 64, the middle of the range (nothing is sent at start-up), and
 *   are kept per side, so switching back continues from the value left
 *   there (not saved).
 * - Relative output (settings, per encoder and side): instead of the value,
 *   the detents turned in the last millisecond (limited to +-63) are sent
 *   as binary offset (64 + n), two's complement (n & 0x7F) or sign and
 *   magnitude (n, or 64 + |n| when turned down). The absolute value of that
 *   side is left as it is.
 * - Upper: while an Upper key is held, the Upper CC (settings, default
 *   CC80, can be off) is 127; it is sent as 127 on the press and 0 on the
 *   release, on the same MIDI channel. A message that cannot be sent (MIDI
 *   not ready) is tried again in the next millisecond.
 * - LED colour: "normal" LED colour of the current layout scaled by the
 *   LED intensity of that layout (settings.c, Confiseur led / intensity).
 * - The LED of the selected side shows its output mode. Absolute: the
 *   colour goes from the "shift" LED colour (STKEY has no shift layer; it
 *   is the colour of value 0) to the normal colour at 127, in proportion to
 *   the value. Relative: the normal colour, and each detent turns the LED
 *   off for BLINK_OFF_MS; it is then on for at least BLINK_ON_MS before the
 *   next blink, so turning on blinks at a steady rate (about 12 per second).
 * - All LEDs are off while the USB bus is suspended (suspend current).
 * - Start-up: all 8 LEDs fade in and out in the same colour (STARTUP_MS)
 *   while the sticks measure their rest position (sticks.c). The normal
 *   display starts when both have finished.
 ******************************************************************************
 */

#include "encoder_midi.h"

#include "encoder.h"
#include "keyboard.h"
#include "keyscan.h"
#include "main.h"
#include "rgb_led.h"
#include "settings.h"
#include "sticks.h"
#include "usb_device.h"

#define SIDES          2U
#define SIDE_LEFT      0U
#define MIDI_CC_STATUS 0xB0U /* | channel (settings) */
#define CC_MAX         127
#define CC_INITIAL     64U /* middle of 0..127 */
#define REL_MAX        63  /* largest step of a relative value */
#define STARTUP_MS     STICKS_CENTER_READY_MS /* fade in for half, fade out for half */
#define BLINK_OFF_MS   40U /* relative: LED off per blink */
#define BLINK_ON_MS    40U /* relative: LED on at least this long between blinks */

static uint8_t side[ENCODER_COUNT];               /* SIDE_LEFT / 1 = right */
/* last value per side */
_Static_assert(ENCODER_COUNT == 4U, "cc_value initialiser below has 4 encoders");
static uint8_t cc_value[ENCODER_COUNT][SIDES] = {
    {CC_INITIAL, CC_INITIAL},
    {CC_INITIAL, CC_INITIAL},
    {CC_INITIAL, CC_INITIAL},
    {CC_INITIAL, CC_INITIAL},
};
static uint8_t prev_sw;
/* Relative blink per encoder: a detent sets blink_pending; blink_off = in the off part since blink_ms. */
static bool blink_pending[ENCODER_COUNT];
static bool blink_off[ENCODER_COUNT];
static uint32_t blink_ms[ENCODER_COUNT];
static bool upper_sent; /* Upper state last sent as the Upper CC */
static bool startup_done;
static uint32_t startup_start_ms;
static bool startup_started;

static uint8_t cc_number(uint32_t enc, uint32_t s)
{
    return Settings_GetMidiCc((uint8_t) enc, (uint8_t) s);
}

/* Relative value of a step (SETTINGS_MIDI_REL_*), limited to +-REL_MAX. */
static uint8_t relative_value(uint8_t mode, int32_t detents)
{
    int32_t const step = (detents > REL_MAX) ? REL_MAX : ((detents < -REL_MAX) ? -REL_MAX : detents);
    switch (mode)
    {
        case SETTINGS_MIDI_REL_OFFSET:
            return (uint8_t) (64 + step);
        case SETTINGS_MIDI_REL_TWOS:
            return (uint8_t) ((uint32_t) step & 0x7FU);
        default: /* SETTINGS_MIDI_REL_SIGN */
            return (step >= 0) ? (uint8_t) step : (uint8_t) (64 - step);
    }
}

/* Upper CC: 127 when an Upper key is pressed, 0 when released (nothing while it is off). */
static void send_upper(void)
{
    bool const held = Keyboard_UpperHeld();
    if (held == upper_sent)
    {
        return;
    }
    uint8_t const setting = Settings_GetUpperCc();
    if ((setting & SETTINGS_UPPER_CC_OFF) != 0U)
    {
        upper_sent = held;
        return;
    }
    if (USB_MidiSend((uint8_t) (MIDI_CC_STATUS | Settings_GetMidiChannel()), (uint8_t) (setting & 0x7FU), held ? (uint8_t) CC_MAX : 0U))
    {
        upper_sent = held;
        g_stkey.midi_sent++;
    }
}

static void update_status(void)
{
    uint32_t sides = 0U;
    uint32_t left  = 0U;
    uint32_t right = 0U;
    for (uint32_t n = 0; n < ENCODER_COUNT; n++)
    {
        sides |= (uint32_t) side[n] << n;
        left |= (uint32_t) cc_value[n][0] << (8U * n);
        right |= (uint32_t) cc_value[n][1] << (8U * n);
    }
    g_stkey.enc_side    = sides;
    g_stkey.cc_value[0] = left;
    g_stkey.cc_value[1] = right;
}

/* rgb scaled by the LED intensity of the current layout and by level
 * (0..255). Black while the USB bus is suspended. */
static void scale_color(uint32_t level, uint8_t rgb[3])
{
    if (USB_Suspended())
    {
        rgb[0] = rgb[1] = rgb[2] = 0U;
        return;
    }

    uint32_t const strength = Settings_GetIntensity(Keyboard_GetLayout()) * level;
    for (uint32_t i = 0; i < 3U; i++)
    {
        rgb[i] = (uint8_t) (((uint32_t) rgb[i] * strength + (255U * 255U / 2U)) / (255U * 255U));
    }
}

/* Normal LED colour of the current layout scaled by its intensity and by level (0..255). */
static void led_color(uint32_t level, uint8_t rgb[3])
{
    Settings_GetLedColor(Keyboard_GetLayout(), SETTINGS_LED_NORMAL, rgb);
    scale_color(level, rgb);
}

/* Absolute value 0..CC_MAX: from the shift LED colour (0) to the normal colour (CC_MAX), scaled by the intensity. */
static void value_color(uint8_t value, uint8_t rgb[3])
{
    uint8_t low[3];
    uint8_t const layout = Keyboard_GetLayout();
    Settings_GetLedColor(layout, SETTINGS_LED_SHIFT, low);
    Settings_GetLedColor(layout, SETTINGS_LED_NORMAL, rgb);
    for (uint32_t i = 0; i < 3U; i++)
    {
        int32_t const diff = (int32_t) rgb[i] - (int32_t) low[i];
        rgb[i]             = (uint8_t) ((int32_t) low[i] + ((diff * (int32_t) value) + ((diff >= 0) ? (CC_MAX / 2) : -(CC_MAX / 2))) / CC_MAX);
    }
    scale_color(255U, rgb);
}

/* Start-up fade. Returns true while it is running (all LEDs set here). */
static bool startup_leds(uint32_t now)
{
    if (startup_done)
    {
        return false;
    }
    if (!startup_started)
    {
        startup_started  = true;
        startup_start_ms = now;
    }

    uint32_t const elapsed = now - startup_start_ms;
    bool const sticks_done = Sticks_CenterReady() || ((g_stkey.init_ok & STKEY_INIT_STICKS) == 0U);
    if ((elapsed >= STARTUP_MS) && sticks_done)
    {
        startup_done = true;
        return false;
    }

    /* Triangle 0 -> 255 -> 0, squared so that the fade looks even. Stays off
     * if the sticks need longer than STARTUP_MS. */
    uint32_t const half  = STARTUP_MS / 2U;
    uint32_t const phase = (elapsed < half) ? elapsed : ((elapsed < STARTUP_MS) ? (STARTUP_MS - elapsed) : 0U);
    uint32_t const ramp  = (phase * 255U) / half;
    uint32_t const level = (ramp * ramp + 127U) / 255U;

    uint8_t rgb[3];
    led_color(level, rgb);
    RgbLed_SetAll(rgb[0], rgb[1], rgb[2]);
    return true;
}

/* Relative: 255, or 0 while a blink is off. Starts a blink when one is pending and the LED has been on for BLINK_ON_MS. */
static uint32_t relative_level(uint32_t n, uint32_t now)
{
    uint32_t const elapsed = now - blink_ms[n];
    if (blink_off[n])
    {
        if (elapsed < BLINK_OFF_MS)
        {
            return 0U;
        }
        blink_off[n] = false;
        blink_ms[n]  = now;
        return 255U;
    }
    if (blink_pending[n] && (elapsed >= BLINK_ON_MS))
    {
        blink_pending[n] = false;
        blink_off[n]     = true;
        blink_ms[n]      = now;
        return 0U;
    }
    return 255U;
}

static void update_leds(uint32_t now)
{
    for (uint32_t n = 0; n < ENCODER_COUNT; n++)
    {
        uint32_t const s = side[n];
        uint8_t rgb[3];
        if (Settings_GetMidiMode((uint8_t) n, (uint8_t) s) == SETTINGS_MIDI_ABSOLUTE)
        {
            value_color(cc_value[n][s], rgb);
        }
        else
        {
            led_color(relative_level(n, now), rgb);
        }

        uint32_t const lit = 2U * n + s;
        for (uint32_t k = 0; k < SIDES; k++)
        {
            uint32_t const index = 2U * n + k;
            if (index == lit)
            {
                RgbLed_Set(index, rgb[0], rgb[1], rgb[2]);
            }
            else
            {
                RgbLed_Set(index, 0U, 0U, 0U);
            }
        }
    }
}

void EncoderMidi_Task(void)
{
    static uint32_t last_ms = 0U;
    uint32_t const now      = HAL_GetTick();
    if (now == last_ms)
    {
        return;
    }
    last_ms = now;

    /* Push: switch the side on the press edge. */
    uint8_t const sw      = Keyscan_GetEncSw();
    uint8_t const pressed = (uint8_t) (sw & (uint8_t) ~prev_sw);
    prev_sw               = sw;

    for (uint32_t n = 0; n < ENCODER_COUNT; n++)
    {
        if ((pressed & (1U << n)) != 0U)
        {
            side[n] ^= 1U;
            blink_pending[n] = false; /* the blink belongs to the other side */
        }

        int32_t const detents = Encoder_TakeDetents(n);
        if (detents == 0)
        {
            continue;
        }

        uint32_t const s   = side[n];
        uint8_t const mode = Settings_GetMidiMode((uint8_t) n, (uint8_t) s);
        if (mode != SETTINGS_MIDI_ABSOLUTE)
        {
            blink_pending[n] = true;
            if (USB_MidiSend((uint8_t) (MIDI_CC_STATUS | Settings_GetMidiChannel()), cc_number(n, s), relative_value(mode, detents)))
            {
                g_stkey.midi_sent++;
            }
            continue;
        }

        int32_t value = (int32_t) cc_value[n][s] + detents;
        if (value < 0)
        {
            value = 0;
        }
        else if (value > CC_MAX)
        {
            value = CC_MAX;
        }
        if ((uint8_t) value == cc_value[n][s])
        {
            continue;
        }
        cc_value[n][s] = (uint8_t) value;

        if (USB_MidiSend((uint8_t) (MIDI_CC_STATUS | Settings_GetMidiChannel()), cc_number(n, s), cc_value[n][s]))
        {
            g_stkey.midi_sent++;
        }
    }

    send_upper();
    update_status();
    if (!startup_leds(now))
    {
        update_leds(now);
    }
}
