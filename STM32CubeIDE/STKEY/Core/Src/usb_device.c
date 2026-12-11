/**
 ******************************************************************************
 * @file    usb_device.c
 * @brief   STKEY: USB (TinyUSB) keyboard + configuration HID + MIDI
 *
 * - USB clock: HSI48, trimmed by CRS to the USB SOF (no PLLQ: 24MHz HSE
 *   cannot give 48MHz together with SYSCLK 170MHz).
 * - HID instance 0: boot keyboard. Its LED output report (Caps Lock etc.)
 *   is stored in g_stkey.host_leds.
 * - HID instance 1: configuration interface. 32-byte OUT reports are passed
 *   to ConfigHid_OnReport(), replies are sent with USB_ConfigSend().
 * - MIDI (USB MIDI 1.0, 1 cable): messages are sent with USB_MidiSend();
 *   messages from the host are read and discarded.
 *
 * Ported from STKEY_Bringup/Core/Src/usb_hid.c (keyboard + MIDI verified
 * on the board).
 ******************************************************************************
 */

#include "usb_device.h"

#include "SEGGER_RTT.h"
#include "config_hid.h"
#include "main.h"
#include "tusb.h"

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

    /* Nothing is done with MIDI from the host: keep the RX FIFO empty. */
    uint8_t packet[4];
    while (tud_midi_available() > 0U)
    {
        (void) tud_midi_packet_read(packet);
    }
}

bool USB_KeyboardReady(void)
{
    return tud_hid_n_ready(USB_HID_INSTANCE_KEYBOARD);
}

bool USB_KeyboardSend(uint8_t modifier, const uint8_t keycodes[6])
{
    return tud_hid_n_keyboard_report(USB_HID_INSTANCE_KEYBOARD, 0, modifier, keycodes);
}

bool USB_Suspended(void)
{
    return tud_suspended();
}

void USB_RemoteWakeup(void)
{
    (void) tud_remote_wakeup();
}

bool USB_ConfigSend(const uint8_t report[USB_CONFIG_REPORT_SIZE])
{
    if (!tud_hid_n_ready(USB_HID_INSTANCE_CONFIG))
    {
        return false;
    }
    return tud_hid_n_report(USB_HID_INSTANCE_CONFIG, 0, report, USB_CONFIG_REPORT_SIZE);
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

/*--------------------------------------------------------------------
 * TinyUSB callbacks
 *--------------------------------------------------------------------*/
uint32_t tusb_time_millis_api(void)
{
    return HAL_GetTick();
}

void tud_mount_cb(void)
{
    g_stkey.usb_mounted   = 1U;
    g_stkey.usb_suspended = 0U;
    g_stkey.usb_mount_count++;
    SEGGER_RTT_printf(0, "USB mounted\r\n");
}

void tud_umount_cb(void)
{
    g_stkey.usb_mounted = 0U;
    SEGGER_RTT_printf(0, "USB unmounted\r\n");
}

void tud_suspend_cb(bool remote_wakeup_en)
{
    (void) remote_wakeup_en;
    g_stkey.usb_suspended = 1U;
}

void tud_resume_cb(void)
{
    g_stkey.usb_suspended = 0U;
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

/*
 * Keyboard: LED output report (SET_REPORT on EP0).
 * Configuration: OUT reports arrive on the interrupt OUT endpoint
 * (report_type OUTPUT, report_id 0); SET_REPORT on EP0 is accepted too.
 */
void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type, uint8_t const* buffer, uint16_t bufsize)
{
    (void) report_id;

    if (report_type != HID_REPORT_TYPE_OUTPUT)
    {
        return;
    }

    if (instance == USB_HID_INSTANCE_KEYBOARD)
    {
        if (bufsize >= 1U)
        {
            g_stkey.host_leds = buffer[0];
        }
    }
    else if (instance == USB_HID_INSTANCE_CONFIG)
    {
        ConfigHid_OnReport(buffer, bufsize);
    }
}
