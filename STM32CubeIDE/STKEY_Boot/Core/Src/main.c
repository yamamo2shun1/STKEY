/**
 ******************************************************************************
 * @file    main.c
 * @brief   STKEY UF2 bootloader
 *
 * Power-on (HSI16, nothing else initialised):
 * - request from the application   -> UF2 mode (TAMP->BKP0R, see uf2_requested())
 * - SW42 (USER_SW, PB10) held      -> UF2 mode
 * - application check fails        -> UF2 mode (reason in g_boot.app_check)
 * - otherwise                      -> jump to the application at BOOT_APP_BASE
 *
 * UF2 mode:
 * - USB mass storage "STKEYBOOT" (HSI48 + CRS, CPU stays on HSI16).
 * - A .uf2 file copied to the drive is programmed into the application
 *   region. When every block has arrived, the CRC32 of the image is written
 *   to the metadata and the MCU resets into the new application.
 * - USER_LED (PB12):
 *     short flash every second   waiting for a UF2 file
 *     fast blink (10Hz)          receiving / programming
 *     steady on                  done, resetting
 *     rapid blink (5Hz)          error: Flash failure or a UF2 file for another
 *                                board / address (see g_boot)
 ******************************************************************************
 */

#include "main.h"

#include "SEGGER_RTT.h"
#include "boot_config.h"
#include "boot_flash.h"
#include "tusb.h"
#include "uf2.h"

#include <string.h>

#define RESET_DELAY_MS       500U /* let the host finish its directory writes */
#define ACTIVITY_HOLD_MS     200U
#define LED_WAIT_PERIOD_MS   1000U
#define LED_WAIT_ON_MS       100U
#define LED_WRITE_HALF_MS    50U
#define LED_ERROR_HALF_MS    100U

volatile BootStatus g_boot;

static uint32_t last_write_ms;

static bool uf2_requested(void);
static bool user_switch_held(void);
static void jump_to_application(void) __attribute__((noreturn));
static void uf2_mode(BootEntryReason reason, BootAppCheck check) __attribute__((noreturn));
static void gpio_init(void);
static bool usb_init(void);
static void led_update(uint32_t now);
static void reset_to_application(void) __attribute__((noreturn));

int main(void)
{
    if (uf2_requested())
    {
        uf2_mode(BOOT_ENTRY_REQUEST, Boot_CheckApplication());
    }

    if (user_switch_held())
    {
        uf2_mode(BOOT_ENTRY_SWITCH, Boot_CheckApplication());
    }

    BootAppCheck const check = Boot_CheckApplication();
    if ((check == BOOT_APP_OK) || (check == BOOT_APP_OK_NO_META))
    {
        jump_to_application();
    }

    uf2_mode(BOOT_ENTRY_APP_INVALID, check);
}

/*
 * The application asks for UF2 mode by writing BOOT_REQUEST_MAGIC to TAMP
 * backup register 0 and resetting. The backup registers keep their value
 * over a system reset and are cleared at power-on (backup domain reset).
 * The flag is cleared here, so the next reset starts the application again,
 * and the PWR / RTCAPB clocks and DBP are put back to their reset state.
 */
static bool uf2_requested(void)
{
    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_RCC_RTCAPB_CLK_ENABLE();

    bool const requested = (TAMP->BKP0R == BOOT_REQUEST_MAGIC);
    if (requested)
    {
        HAL_PWR_EnableBkUpAccess();
        (void) PWR->CR1; /* DBP set before the write */
        TAMP->BKP0R = 0U;
        (void) TAMP->BKP0R;
        HAL_PWR_DisableBkUpAccess();
    }

    __HAL_RCC_RTCAPB_CLK_DISABLE();
    __HAL_RCC_PWR_CLK_DISABLE();

    return requested;
}

/*
 * SW42 connects PB10 to GND and has 100nF across it, so after power-on the
 * line rises through the internal pull-up (~40k, tau ~4ms). The switch counts
 * as held when PB10 is still low after BOOT_SW_RELEASE_TIMEOUT_MS.
 * SysTick is polled (no interrupt) and everything is put back to its reset
 * state afterwards.
 */
static bool user_switch_held(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOB_CLK_ENABLE();
    gpio.Pin  = USER_SW_Pin;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(USER_SW_GPIO_Port, &gpio);

    SysTick->LOAD = (HSI_VALUE / 1000U) - 1U;
    SysTick->VAL  = 0U;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;

    bool released = false;
    for (uint32_t ms = 0U; ms < BOOT_SW_RELEASE_TIMEOUT_MS;)
    {
        if (HAL_GPIO_ReadPin(USER_SW_GPIO_Port, USER_SW_Pin) == GPIO_PIN_SET)
        {
            released = true;
            break;
        }
        if ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) != 0U)
        {
            ms++;
        }
    }

    SysTick->CTRL = 0U;
    SysTick->LOAD = 0U;
    SysTick->VAL  = 0U;

    __HAL_RCC_GPIOB_FORCE_RESET();
    __HAL_RCC_GPIOB_RELEASE_RESET();
    __HAL_RCC_GPIOB_CLK_DISABLE();

    return !released;
}

static void jump_to_application(void)
{
    uint32_t const sp = *(uint32_t const*) (BOOT_APP_BASE + 0U);
    uint32_t const pc = *(uint32_t const*) (BOOT_APP_BASE + 4U);

    /* The application's SystemInit sets VTOR again; set it here as well. */
    SCB->VTOR = BOOT_APP_BASE;
    __DSB();
    __ISB();

    __asm volatile("msr msp, %0\n\t"
                   "bx  %1\n\t"
                   :
                   : "r"(sp), "r"(pc)
                   : "memory");
    __builtin_unreachable();
}

static void uf2_mode(BootEntryReason reason, BootAppCheck check)
{
    HAL_Init(); /* SysTick 1ms on HSI16 */
    gpio_init();

    /* Read back what was just programmed, not a cached copy. */
    __HAL_FLASH_DATA_CACHE_DISABLE();
    __HAL_FLASH_DATA_CACHE_RESET();

    g_boot.magic        = BOOT_STATUS_MAGIC;
    g_boot.entry_reason = (uint32_t) reason;
    g_boot.app_check    = (uint32_t) check;
    g_boot.page_size    = BootFlash_PageSize();

    SEGGER_RTT_Init();
    SEGGER_RTT_printf(0, "\r\nSTKEY UF2 bootloader: %s (app check %u), page %u bytes\r\n", (reason == BOOT_ENTRY_SWITCH) ? "SW42 held" : "no valid application",
                      (unsigned) check, (unsigned) g_boot.page_size);

    Uf2_Init();
    g_boot.usb_init_ok = usb_init() ? 1U : 0U;
    SEGGER_RTT_printf(0, "USB init: %s\r\n", g_boot.usb_init_ok ? "OK" : "FAILED");

    uint32_t done_ms = 0U;

    while (1)
    {
        tud_task();

        uint32_t const now = HAL_GetTick();
        g_boot.usb_mounted = tud_mounted() ? 1U : 0U;

        if ((g_boot.complete == 0U) && Uf2_IsComplete())
        {
            uint32_t const size = Uf2_ImageSize();
            uint32_t const crc  = BootFlash_Crc32(BOOT_APP_BASE, size);

            g_boot.image_size = size;
            g_boot.image_crc  = crc;
            g_boot.complete   = BootMeta_Write(BOOT_META_STATE_VALID, size, crc) ? 1U : 2U;
            done_ms           = now;

            SEGGER_RTT_printf(0, "UF2 complete: %u blocks, %u bytes, CRC 0x%08X, metadata %s\r\n", (unsigned) Uf2_BlocksWritten(), (unsigned) size, (unsigned) crc,
                              (g_boot.complete == 1U) ? "written" : "FAILED");
        }

        if ((g_boot.complete == 1U) && ((now - done_ms) >= RESET_DELAY_MS))
        {
            reset_to_application();
        }

        led_update(now);
    }
}

void Boot_NoteUf2Result(Uf2BlockResult result)
{
    switch (result)
    {
    case UF2_BLOCK_WRITTEN:
        g_boot.blocks_written  = Uf2_BlocksWritten();
        g_boot.blocks_expected = Uf2_BlocksExpected();
        last_write_ms          = HAL_GetTick();
        break;
    case UF2_BLOCK_DUPLICATE:
        g_boot.blocks_duplicate++;
        break;
    case UF2_BLOCK_REJECTED:
        if (g_boot.blocks_rejected++ == 0U)
        {
            SEGGER_RTT_printf(0, "UF2 block rejected (family / address / layout)\r\n");
        }
        break;
    case UF2_BLOCK_FLASH_ERROR:
        if (g_boot.flash_errors++ == 0U)
        {
            SEGGER_RTT_printf(0, "Flash erase / program / verify failed\r\n");
        }
        break;
    default:
        break;
    }
}

static void gpio_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOB_CLK_ENABLE();

    HAL_GPIO_WritePin(USER_LED_GPIO_Port, USER_LED_Pin, GPIO_PIN_RESET);
    gpio.Pin   = USER_LED_Pin;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(USER_LED_GPIO_Port, &gpio);
}

/* Same USB clock setup as the bring-up firmware: HSI48 trimmed by CRS to the USB SOF. */
static bool usb_init(void)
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

    __HAL_RCC_USB_CLK_ENABLE();

    tusb_rhport_init_t const dev_init = {
        .role  = TUSB_ROLE_DEVICE,
        .speed = TUSB_SPEED_FULL,
    };
    return tusb_init(BOARD_TUD_RHPORT, &dev_init);
}

static void led_update(uint32_t now)
{
    bool on;

    if ((g_boot.flash_errors != 0U) || (g_boot.complete == 2U) || ((g_boot.blocks_rejected != 0U) && (g_boot.blocks_written == 0U)))
    {
        on = ((now / LED_ERROR_HALF_MS) % 2U) == 0U;
    }
    else if (g_boot.complete == 1U)
    {
        on = true;
    }
    else if ((g_boot.blocks_written != 0U) && ((now - last_write_ms) < ACTIVITY_HOLD_MS))
    {
        on = ((now / LED_WRITE_HALF_MS) % 2U) == 0U;
    }
    else
    {
        on = (now % LED_WAIT_PERIOD_MS) < LED_WAIT_ON_MS;
    }

    HAL_GPIO_WritePin(USER_LED_GPIO_Port, USER_LED_Pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static void reset_to_application(void)
{
    tud_disconnect();
    HAL_Delay(20U);

    /*
     * SRAM survives the reset: remove this RTT control block so that the
     * J-Link RTT search finds the application's block instead.
     */
    memset((void*) &_SEGGER_RTT, 0, sizeof(_SEGGER_RTT));

    NVIC_SystemReset();
}

void Error_Handler(void)
{
    __disable_irq();
    HAL_GPIO_WritePin(USER_LED_GPIO_Port, USER_LED_Pin, GPIO_PIN_SET);
    while (1)
    {
    }
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t* file, uint32_t line)
{
    (void) file;
    (void) line;
    Error_Handler();
}
#endif /* USE_FULL_ASSERT */
