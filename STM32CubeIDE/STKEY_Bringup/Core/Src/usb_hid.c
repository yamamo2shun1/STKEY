/**
 ******************************************************************************
 * @file    usb_hid.c
 * @brief   STKEY bring-up: USB (TinyUSB) HID keyboard + MIDI
 *
 * - USB clock: HSI48, trimmed by CRS to the USB SOF (no PLLQ: 24MHz HSE
 *   cannot give 48MHz together with SYSCLK 170MHz).
 * - Key matrix (keyscan.c) is sent with a position test map
 *   (US layout positions: 1..0 / q..p / a..; / z x c v - - m , . /).
 * - USER_SW (SW42, PB10, active low) is only counted.
 * - The keyboard LED output report (Caps Lock etc.) is stored in
 *   g_bringup.host_leds and printed over RTT.
 * - MIDI (USB MIDI 1.0, 1 cable): messages from the encoders are sent with
 *   USB_MidiSend(); messages from the host are read and discarded.
 ******************************************************************************
 */

#include "usb_hid.h"

#include "SEGGER_RTT.h"
#include "keyscan.h"
#include "main.h"
#include "tusb.h"

#include <string.h>

#define USER_SW_DEBOUNCE_MS 10U

/* Position test map, row 1 = top, column 1 = left (SW1 = top left). */
static uint8_t const test_keymap[KEYSCAN_ROWS][KEYSCAN_COLS] = {
    {HID_KEY_1, HID_KEY_2, HID_KEY_3, HID_KEY_4, HID_KEY_5, HID_KEY_6, HID_KEY_7, HID_KEY_8, HID_KEY_9, HID_KEY_0},
    {HID_KEY_Q, HID_KEY_W, HID_KEY_E, HID_KEY_R, HID_KEY_T, HID_KEY_Y, HID_KEY_U, HID_KEY_I, HID_KEY_O, HID_KEY_P},
    {HID_KEY_A, HID_KEY_S, HID_KEY_D, HID_KEY_F, HID_KEY_G, HID_KEY_H, HID_KEY_J, HID_KEY_K, HID_KEY_L, HID_KEY_SEMICOLON},
    {HID_KEY_Z, HID_KEY_X, HID_KEY_C, HID_KEY_V, HID_KEY_NONE, HID_KEY_NONE, HID_KEY_M, HID_KEY_COMMA, HID_KEY_PERIOD, HID_KEY_SLASH},
};

static bool sw_raw_pressed    = false;
static bool sw_stable_pressed = false;
static uint32_t sw_changed_ms = 0U;
static uint8_t sent_keycodes[6];

static void USB_KeyTest_Task(void);

bool USB_Init(void)
{
    RCC_OscInitTypeDef osc         = {0};
    RCC_PeriphCLKInitTypeDef clk48 = {0};
    RCC_CRSInitTypeDef crs         = {0};

    osc.OscillatorType = RCC_OSCILLATORTYPE_HSI48;
    osc.HSI48State     = RCC_HSI48_ON;
    osc.PLL.PLLState   = RCC_PLL_NONE;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK)
    {
        return false;
    }

    clk48.PeriphClockSelection = RCC_PERIPHCLK_USB;
    clk48.UsbClockSelection    = RCC_USBCLKSOURCE_HSI48;
    if (HAL_RCCEx_PeriphCLKConfig(&clk48) != HAL_OK)
    {
        return false;
    }

    __HAL_RCC_CRS_CLK_ENABLE();
    crs.Prescaler             = RCC_CRS_SYNC_DIV1;
    crs.Source                = RCC_CRS_SYNC_SOURCE_USB;
    crs.Polarity              = RCC_CRS_SYNC_POLARITY_RISING;
    crs.ReloadValue           = __HAL_RCC_CRS_RELOADVALUE_CALCULATE(48000000U, 1000U);
    crs.ErrorLimitValue       = RCC_CRS_ERRORLIMIT_DEFAULT;
    crs.HSI48CalibrationValue = RCC_CRS_HSI48CALIBRATION_DEFAULT;
    HAL_RCCEx_CRSConfig(&crs);

    /* PA11 / PA12 are taken over by the USB peripheral; no GPIO setup needed. */
    __HAL_RCC_USB_CLK_ENABLE();

    tusb_rhport_init_t const dev_init = {
        .role  = TUSB_ROLE_DEVICE,
        .speed = TUSB_SPEED_FULL,
    };
    return tusb_init(BOARD_TUD_RHPORT, &dev_init);
}

void USB_Task(void)
{
    tud_task();
    USB_KeyTest_Task();

    /* Nothing is done with MIDI from the host yet: keep the RX FIFO empty. */
    uint8_t packet[4];
    while (tud_midi_available() > 0U)
    {
        (void) tud_midi_packet_read(packet);
    }
}

bool USB_MidiSend(uint8_t status, uint8_t data1, uint8_t data2)
{
    if (!tud_midi_mounted())
    {
        return false;
    }
    /* USB MIDI event packet: cable 0, code index = status high nibble (channel voice messages) */
    uint8_t const packet[4] = {(uint8_t) (status >> 4), status, data1, data2};
    return tud_midi_packet_write(packet);
}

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
            if (((keys & (1U << col)) != 0U) && (test_keymap[row][col] != HID_KEY_NONE))
            {
                if (pressed < 6U)
                {
                    keycode[pressed] = test_keymap[row][col];
                }
                pressed++;
            }
        }
    }
    return pressed;
}

/* Debounce USER_SW (count only) and send the matrix test map on change. */
static void USB_KeyTest_Task(void)
{
    static uint32_t last_ms = 0U;
    uint32_t const now      = HAL_GetTick();
    if (now == last_ms)
    {
        return;
    }
    last_ms = now;

    bool const raw = (HAL_GPIO_ReadPin(USER_SW_GPIO_Port, USER_SW_Pin) == GPIO_PIN_RESET);
    if (raw != sw_raw_pressed)
    {
        sw_raw_pressed = raw;
        sw_changed_ms  = now;
    }
    else if ((raw != sw_stable_pressed) && ((now - sw_changed_ms) >= USER_SW_DEBOUNCE_MS))
    {
        sw_stable_pressed = raw;
        if (raw)
        {
            g_bringup.user_sw_presses++;
        }
        SEGGER_RTT_printf(0, "USER_SW %s\r\n", raw ? "pressed" : "released");
    }

    uint8_t keycode[6];
    uint32_t const pressed = build_keycodes(keycode);

    if ((pressed > 0U) && tud_suspended())
    {
        /* Host enabled remote wakeup: request resume, report after resume. */
        tud_remote_wakeup();
        return;
    }

    if ((memcmp(keycode, sent_keycodes, sizeof(sent_keycodes)) == 0) || !tud_hid_ready())
    {
        return;
    }

    if (tud_hid_keyboard_report(0, 0, keycode))
    {
        memcpy(sent_keycodes, keycode, sizeof(sent_keycodes));
        if (pressed > 0U)
        {
            g_bringup.keys_sent++;
        }
    }
}

/*--------------------------------------------------------------------
 * TinyUSB callbacks
 *--------------------------------------------------------------------*/
uint32_t tusb_time_millis_api(void)
{
    return HAL_GetTick();
}

void tud_mount_cb(void)
{
    g_bringup.usb_mounted   = 1U;
    g_bringup.usb_suspended = 0U;
    g_bringup.usb_mount_count++;
    SEGGER_RTT_printf(0, "USB mounted\r\n");
}

void tud_umount_cb(void)
{
    g_bringup.usb_mounted = 0U;
    SEGGER_RTT_printf(0, "USB unmounted\r\n");
}

void tud_suspend_cb(bool remote_wakeup_en)
{
    g_bringup.usb_suspended = 1U;
    SEGGER_RTT_printf(0, "USB suspended (remote wakeup %s)\r\n", remote_wakeup_en ? "enabled" : "disabled");
}

void tud_resume_cb(void)
{
    g_bringup.usb_suspended = 0U;
    SEGGER_RTT_printf(0, "USB resumed\r\n");
}

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type, uint8_t* buffer, uint16_t reqlen)
{
    (void) instance;
    (void) report_id;
    (void) report_type;
    (void) buffer;
    (void) reqlen;
    return 0;
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type, uint8_t const* buffer, uint16_t bufsize)
{
    (void) instance;
    (void) report_id;

    if ((report_type == HID_REPORT_TYPE_OUTPUT) && (bufsize >= 1U))
    {
        uint8_t const leds = buffer[0];
        g_bringup.host_leds = leds;
        SEGGER_RTT_printf(0, "Host LEDs 0x%02X (Caps Lock %s)\r\n", (unsigned) leds, (leds & KEYBOARD_LED_CAPSLOCK) ? "on" : "off");
    }
}
