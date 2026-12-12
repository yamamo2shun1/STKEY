/**
 ******************************************************************************
 * @file    main.c
 * @brief   STKEY firmware
 *
 * Started by the UF2 bootloader (STKEY_Boot) at 0x08008000; the vector
 * table offset is set by SystemInit() (VECT_TAB_OFFSET).
 *
 * - Starts the 24MHz HSE (SG-310SCF, bypass mode) and measures its frequency
 *   with TIM17 (input MCO = HSE/16) against HSI16 before switching to it.
 * - Runs SYSCLK at 170MHz from HSE via PLL when the HSE check passes,
 *   otherwise stays on HSI16 (the RGB LEDs are then disabled: their bit
 *   timing needs TIM8 at 170MHz).
 * - USB composite device: keyboard + configuration HID + MIDI
 *   (usb_device.c, usb_descriptors.c). Keymap and layers: keyboard.c,
 *   keymap.c. Encoders -> MIDI CC and the RGB LEDs: encoder_midi.c.
 * - USER_LED (PB12): Caps Lock (on while the host sets Caps Lock, off
 *   while not configured or suspended), 5Hz blink = HSE/clock error,
 *   steady on = Error_Handler.
 * - Status is kept in g_stkey (jlink/status.ps1) and printed over SEGGER
 *   RTT channel 0 at start-up.
 * - Why the MCU restarted (RCC_CSR reset flags) and how many times it has
 *   started since power-on (TAMP BKP1R) are recorded at start-up, for the
 *   configurator (config_hid.c, 0xFC) to show.
 *
 * Hardware drivers (keyscan.c, sticks.c, rgb_led.c, encoder.c) are ported
 * from STKEY_Bringup, where they were verified on the board.
 ******************************************************************************
 */

#include "main.h"

#include "SEGGER_RTT.h"
#include "encoder.h"
#include "encoder_midi.h"
#include "keyboard.h"
#include "keyscan.h"
#include "rgb_led.h"
#include "stick_input.h"
#include "sticks.h"
#include "usb_device.h"

#define STKEY_MAGIC               0x4D4B5453UL /* "STKM" */

#define HSE_MEASURE_MCO_PRESCALER     16U  /* RCC MCOPRE = /16 */
#define HSE_MEASURE_IC_PRESCALER      8U   /* TIM17 IC1PSC = /8 */
#define HSE_MEASURE_CAPTURES          512U /* number of captured periods to average (~2.7ms) */
#define HSE_MEASURE_TIMEOUT_OVERFLOWS 5U   /* TIM17 overflows (~20ms) */

#define BLINK_HALF_PERIOD_ERR_MS  100U
#define HOST_LED_CAPS_LOCK        (1UL << 1) /* keyboard LED output report */

volatile StkeyStatus g_stkey;

static void GPIO_Init(void);
static bool HSE_Start(void);
static uint32_t HSE_MeasureHz(void);
static bool SystemClock_Config(void);
static void SystemClock_RecordStatus(void);
static const char* Stkey_ErrorString(StkeyError error);

/*
 * Record the reset flags (then clear them) and count the starts in TAMP BKP1R
 * (BKP0R is the UF2 request, config_hid.c). The backup registers keep their
 * value over a system reset and are cleared when the power goes away, so
 * boot_count = 1 means "first start since power-on". The bootloader leaves
 * both alone.
 */
static void record_reset(void)
{
    g_stkey.reset_flags = RCC->CSR >> 24;
    SET_BIT(RCC->CSR, RCC_CSR_RMVF);

    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_RCC_RTCAPB_CLK_ENABLE();
    HAL_PWR_EnableBkUpAccess();
    uint32_t const count = TAMP->BKP1R + 1U;
    TAMP->BKP1R          = count;
    g_stkey.boot_count   = count;
}

/* Run Init and record it in g_stkey.init_ok. */
static void init_module(bool (*init)(void), uint32_t bit, const char* name)
{
    bool const ok = init();
    if (ok)
    {
        g_stkey.init_ok |= bit;
    }
    SEGGER_RTT_printf(0, "%-12s : %s\r\n", name, ok ? "OK" : "FAILED");
}

int main(void)
{
    g_stkey.magic      = STKEY_MAGIC;
    g_stkey.fw_version = STKEY_FW_BCD;
    g_stkey.error      = STKEY_OK;

    /* Runs on HSI16 after reset; SysTick 1ms is configured here. */
    HAL_Init();
    record_reset();

    GPIO_Init();
    Keyscan_Init();
    Keyboard_Init();

    SEGGER_RTT_Init();
    SEGGER_RTT_printf(0, "\r\nSTKEY firmware %x.%02x\r\n", (unsigned) (STKEY_FW_BCD >> 8), (unsigned) (STKEY_FW_BCD & 0xFFU));
    SEGGER_RTT_printf(0, "reset flags  : 0x%02x, start %u since power-on\r\n", (unsigned) g_stkey.reset_flags, (unsigned) g_stkey.boot_count);

    if (!HSE_Start())
    {
        g_stkey.error = STKEY_ERR_HSE_NOT_READY;
    }
    else
    {
        g_stkey.hse_ready = 1U;

        const uint32_t hse_hz   = HSE_MeasureHz();
        g_stkey.hse_measured_hz = hse_hz;

        const uint32_t tolerance_hz = (uint32_t) (((uint64_t) HSE_EXPECTED_HZ * HSE_TOLERANCE_PPM) / 1000000ULL);
        if (hse_hz == 0U)
        {
            g_stkey.error = STKEY_ERR_HSE_MEASURE_TIMEOUT;
        }
        else if ((hse_hz < (HSE_EXPECTED_HZ - tolerance_hz)) || (hse_hz > (HSE_EXPECTED_HZ + tolerance_hz)))
        {
            g_stkey.error = STKEY_ERR_HSE_FREQ_OUT_OF_RANGE;
        }
        else if (!SystemClock_Config())
        {
            g_stkey.error = STKEY_ERR_PLL_CONFIG;
        }
        else
        {
            /* Fall back to HSI16 automatically if HSE stops while running. */
            HAL_RCC_EnableCSS();
        }
    }

    SystemClock_RecordStatus();

    SEGGER_RTT_printf(0, "HSE measured : %u Hz (expected %u Hz)\r\n", (unsigned) g_stkey.hse_measured_hz, (unsigned) HSE_EXPECTED_HZ);
    SEGGER_RTT_printf(0, "SYSCLK       : %u Hz (SWS=%u)\r\n", (unsigned) g_stkey.sysclk_hz, (unsigned) g_stkey.sysclk_source);
    SEGGER_RTT_printf(0, "status       : %s\r\n", Stkey_ErrorString(g_stkey.error));

    /* USB does not depend on HSE: the 48MHz clock comes from HSI48 + CRS. */
    init_module(USB_Init, STKEY_INIT_USB, "USB");
    /* After SystemClock_Config(): the ADC12 kernel clock is SYSCLK. */
    init_module(Sticks_Init, STKEY_INIT_STICKS, "sticks");
    /* After SystemClock_Config(): the LED bit timing assumes TIM8 at 170MHz. */
    init_module(RgbLed_Init, STKEY_INIT_LEDS, "RGB LEDs");
    /* After SystemClock_Config(): the TIM7 prescaler is taken from PCLK1. */
    init_module(Encoder_Init, STKEY_INIT_ENCODER, "encoders");

    uint32_t last_toggle = HAL_GetTick();

    while (1)
    {
        Keyscan_Task();
        Sticks_Task();
        StickInput_Task();
        USB_Task();
        Keyboard_Task();
        EncoderMidi_Task();
        RgbLed_Task();

        if (g_stkey.error == STKEY_OK)
        {
            bool const caps_lock = (g_stkey.usb_mounted != 0U) && (g_stkey.usb_suspended == 0U) && ((g_stkey.host_leds & HOST_LED_CAPS_LOCK) != 0U);
            HAL_GPIO_WritePin(USER_LED_GPIO_Port, USER_LED_Pin, caps_lock ? GPIO_PIN_SET : GPIO_PIN_RESET);
        }
        else
        {
            const uint32_t now = HAL_GetTick();
            if ((now - last_toggle) >= BLINK_HALF_PERIOD_ERR_MS)
            {
                last_toggle = now;
                HAL_GPIO_TogglePin(USER_LED_GPIO_Port, USER_LED_Pin);
            }
        }
    }
}

static void GPIO_Init(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOF_CLK_ENABLE();

    HAL_GPIO_WritePin(USER_LED_GPIO_Port, USER_LED_Pin, GPIO_PIN_RESET);

    gpio.Pin   = USER_LED_Pin;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(USER_LED_GPIO_Port, &gpio);

    gpio.Pin  = USER_SW_Pin;
    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(USER_SW_GPIO_Port, &gpio);
}

/* X1 is an oscillator (not a crystal), so HSE is used in bypass mode. */
static bool HSE_Start(void)
{
    RCC_OscInitTypeDef osc = {0};

    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    osc.HSEState       = RCC_HSE_BYPASS;
    osc.PLL.PLLState   = RCC_PLL_NONE;

    return (HAL_RCC_OscConfig(&osc) == HAL_OK);
}

/*
 * Measure HSE with TIM17 input capture.
 * TI1 = MCO (MCOSEL = HSE, MCOPRE = /16), IC prescaler /8.
 * The MCO signal is only used internally: PA8 / PG10 are not switched to the
 * MCO alternate function (PA8 is ENC3_A, PG10 is NRST).
 * (TI1 = HSE/32 was tried first, but no capture occurred on the board.)
 *
 * Must be called while SYSCLK = HSI16 and APB2 is not divided, so that the
 * timer counts at HSI_VALUE. A capture arrives every ~85 timer ticks, so
 * interrupts are masked while polling. Returns 0 on timeout.
 */
static uint32_t HSE_MeasureHz(void)
{
    const uint32_t cfgr_saved = RCC->CFGR & (RCC_CFGR_MCOSEL | RCC_CFGR_MCOPRE);

    MODIFY_REG(RCC->CFGR, RCC_CFGR_MCOSEL | RCC_CFGR_MCOPRE, RCC_MCO1SOURCE_HSE | RCC_MCODIV_16);

    __HAL_RCC_TIM17_CLK_ENABLE();

    TIM17->CR1   = 0U;
    TIM17->PSC   = 0U;
    TIM17->ARR   = 0xFFFFU;
    TIM17->TISEL = TIM_TIM17_TI1_MCO;
    /* CC1 as input on TI1, capture every 8 events, no filter */
    TIM17->CCMR1 = TIM_CCMR1_CC1S_0 | TIM_CCMR1_IC1PSC_0 | TIM_CCMR1_IC1PSC_1;
    TIM17->CCER  = TIM_CCER_CC1E;
    TIM17->EGR   = TIM_EGR_UG;
    TIM17->SR    = 0U;

    const uint32_t primask = __get_PRIMASK();
    __disable_irq();

    TIM17->CR1 = TIM_CR1_CEN;

    uint32_t total_ticks = 0U;
    uint32_t captures    = 0U;
    uint32_t overflows   = 0U;
    uint16_t previous    = 0U;
    bool have_previous   = false;
    bool timed_out       = false;

    while (captures < HSE_MEASURE_CAPTURES)
    {
        const uint32_t sr = TIM17->SR;

        if ((sr & TIM_SR_CC1OF) != 0U)
        {
            /* A capture was missed: restart the accumulation. */
            TIM17->SR     = ~(TIM_SR_CC1OF | TIM_SR_CC1IF);
            total_ticks   = 0U;
            captures      = 0U;
            have_previous = false;
        }
        else if ((sr & TIM_SR_CC1IF) != 0U)
        {
            const uint16_t capture = (uint16_t) TIM17->CCR1; /* clears CC1IF */
            if (have_previous)
            {
                total_ticks += (uint16_t) (capture - previous);
                captures++;
            }
            previous      = capture;
            have_previous = true;
        }

        /* Timeout: one overflow is 65536 / 16MHz = 4.1ms */
        if ((sr & TIM_SR_UIF) != 0U)
        {
            TIM17->SR = ~TIM_SR_UIF;
            if (++overflows > HSE_MEASURE_TIMEOUT_OVERFLOWS)
            {
                timed_out = true;
                break;
            }
        }
    }

    TIM17->CR1 = 0U;
    __set_PRIMASK(primask);

    __HAL_RCC_TIM17_FORCE_RESET();
    __HAL_RCC_TIM17_RELEASE_RESET();
    __HAL_RCC_TIM17_CLK_DISABLE();

    MODIFY_REG(RCC->CFGR, RCC_CFGR_MCOSEL | RCC_CFGR_MCOPRE, cfgr_saved);

    if (timed_out || (total_ticks == 0U))
    {
        return 0U;
    }

    /* f_HSE = f_HSI * MCO prescaler * IC prescaler * captures / ticks */
    return (uint32_t) (((uint64_t) HSI_VALUE * HSE_MEASURE_MCO_PRESCALER * HSE_MEASURE_IC_PRESCALER * captures) / total_ticks);
}

/*
 * SYSCLK = HSE 24MHz / M6 * N85 / R2 = 170MHz (Range 1 boost, 4 wait states).
 * AHB / APB1 / APB2 are not divided. PLLP/PLLQ outputs are not enabled.
 */
static bool SystemClock_Config(void)
{
    RCC_OscInitTypeDef osc = {0};
    RCC_ClkInitTypeDef clk = {0};

    if (HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1_BOOST) != HAL_OK)
    {
        return false;
    }

    /* HSE is already running (HSE_Start); only the PLL is configured here. */
    osc.OscillatorType = RCC_OSCILLATORTYPE_NONE;
    osc.PLL.PLLState   = RCC_PLL_ON;
    osc.PLL.PLLSource  = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLM       = RCC_PLLM_DIV6;
    osc.PLL.PLLN       = 85;
    osc.PLL.PLLP       = RCC_PLLP_DIV2;
    osc.PLL.PLLQ       = RCC_PLLQ_DIV2;
    osc.PLL.PLLR       = RCC_PLLR_DIV2;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK)
    {
        return false;
    }

    clk.ClockType      = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider  = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV1;
    clk.APB2CLKDivider = RCC_HCLK_DIV1;

    return (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_4) == HAL_OK);
}

static void SystemClock_RecordStatus(void)
{
    SystemCoreClockUpdate();
    g_stkey.sysclk_hz     = SystemCoreClock;
    g_stkey.sysclk_source = (RCC->CFGR & RCC_CFGR_SWS) >> RCC_CFGR_SWS_Pos;
}

static const char* Stkey_ErrorString(StkeyError error)
{
    switch (error)
    {
    case STKEY_OK:
        return "OK";
    case STKEY_ERR_HSE_NOT_READY:
        return "ERROR: HSE not ready";
    case STKEY_ERR_HSE_MEASURE_TIMEOUT:
        return "ERROR: HSE measurement timeout";
    case STKEY_ERR_HSE_FREQ_OUT_OF_RANGE:
        return "ERROR: HSE frequency out of range";
    case STKEY_ERR_PLL_CONFIG:
        return "ERROR: PLL configuration failed";
    case STKEY_ERR_CSS_DETECTED:
        return "ERROR: HSE failure detected by CSS";
    default:
        return "ERROR: unknown";
    }
}

/* Called from NMI_Handler when the clock security system detects an HSE failure. */
void HAL_RCC_CSSCallback(void)
{
    g_stkey.css_detected = 1U;
    g_stkey.error        = STKEY_ERR_CSS_DETECTED;

    /* Hardware has switched SYSCLK to HSI16: keep the 1ms tick correct. */
    SystemClock_RecordStatus();
    HAL_InitTick(uwTickPrio);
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
