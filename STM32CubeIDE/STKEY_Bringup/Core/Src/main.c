/**
 ******************************************************************************
 * @file    main.c
 * @brief   STKEY bring-up firmware
 *
 * Step 1: SWD / HSE / status LED
 *
 * - Starts the 24MHz HSE (SG-310SCF, bypass mode) and measures its frequency
 *   with TIM17 (input MCO = HSE/16) against HSI16 before switching to it.
 * - Runs SYSCLK at 170MHz from HSE via PLL when the HSE check passes,
 *   otherwise stays on HSI16.
 * - USER_LED (PB12): 1Hz blink = OK, 5Hz blink = HSE/clock error,
 *   steady on = Error_Handler.
 * - Status is kept in g_bringup (read it with the debugger) and printed
 *   over SEGGER RTT channel 0.
 *
 * Step 2: USB enumeration (TinyUSB, HID boot keyboard only)
 *
 * Step 3: key scan (74HC164 + 74HC165 x3, see keyscan.c)
 * - Keys are sent over USB with a position test map (see usb_hid.c).
 *
 * Step 4: analog sticks on ADC2 with DMA (see sticks.c)
 *
 * Step 5: RGB LEDs (ICLED x8, TIM8_CH1 + DMA, see rgb_led.c)
 *
 * Step 6: rotary encoders (TIM7 4kHz sampling, see encoder.c) and
 *         USB HID + MIDI composite device (see usb_descriptors.c)
 ******************************************************************************
 */

#include "main.h"

#include "SEGGER_RTT.h"
#include "encoder.h"
#include "keyscan.h"
#include "rgb_led.h"
#include "sticks.h"
#include "usb_hid.h"

#define BRINGUP_MAGIC             0x53544B59UL /* "STKY" */

#define HSE_MEASURE_MCO_PRESCALER     16U  /* RCC MCOPRE = /16 */
#define HSE_MEASURE_IC_PRESCALER      8U   /* TIM17 IC1PSC = /8 */
#define HSE_MEASURE_CAPTURES          512U /* number of captured periods to average (~2.7ms) */
#define HSE_MEASURE_TIMEOUT_OVERFLOWS 5U   /* TIM17 overflows (~20ms) */

#define BLINK_HALF_PERIOD_OK_MS   500U
#define BLINK_HALF_PERIOD_ERR_MS  100U

volatile BringupStatus g_bringup;

static void GPIO_Init(void);
static bool HSE_Start(void);
static uint32_t HSE_MeasureHz(void);
static bool SystemClock_Config(void);
static void SystemClock_RecordStatus(void);
static const char* Bringup_ErrorString(BringupError error);

int main(void)
{
    g_bringup.magic = BRINGUP_MAGIC;
    g_bringup.error = BRINGUP_OK;

    /* Runs on HSI16 after reset; SysTick 1ms is configured here. */
    HAL_Init();

    GPIO_Init();
    Keyscan_Init();

    SEGGER_RTT_Init();
    SEGGER_RTT_printf(0, "\r\nSTKEY bring-up: SWD / HSE / LED / USB HID+MIDI / keys / ADC / RGB LED / encoders\r\n");

    if (!HSE_Start())
    {
        g_bringup.error = BRINGUP_ERR_HSE_NOT_READY;
    }
    else
    {
        g_bringup.hse_ready = 1U;

        const uint32_t hse_hz      = HSE_MeasureHz();
        g_bringup.hse_measured_hz = hse_hz;

        const uint32_t tolerance_hz = (uint32_t) (((uint64_t) HSE_EXPECTED_HZ * HSE_TOLERANCE_PPM) / 1000000ULL);
        if (hse_hz == 0U)
        {
            g_bringup.error = BRINGUP_ERR_HSE_MEASURE_TIMEOUT;
        }
        else if ((hse_hz < (HSE_EXPECTED_HZ - tolerance_hz)) || (hse_hz > (HSE_EXPECTED_HZ + tolerance_hz)))
        {
            g_bringup.error = BRINGUP_ERR_HSE_FREQ_OUT_OF_RANGE;
        }
        else if (!SystemClock_Config())
        {
            g_bringup.error = BRINGUP_ERR_PLL_CONFIG;
        }
        else
        {
            /* Fall back to HSI16 automatically if HSE stops while running. */
            HAL_RCC_EnableCSS();
        }
    }

    SystemClock_RecordStatus();

    SEGGER_RTT_printf(0, "HSE ready    : %u\r\n", (unsigned) g_bringup.hse_ready);
    SEGGER_RTT_printf(0, "HSE measured : %u Hz (expected %u Hz)\r\n", (unsigned) g_bringup.hse_measured_hz, (unsigned) HSE_EXPECTED_HZ);
    SEGGER_RTT_printf(0, "SYSCLK       : %u Hz (SWS=%u)\r\n", (unsigned) g_bringup.sysclk_hz, (unsigned) g_bringup.sysclk_source);
    SEGGER_RTT_printf(0, "status       : %s\r\n", Bringup_ErrorString(g_bringup.error));

    /* USB does not depend on HSE: the 48MHz clock comes from HSI48 + CRS. */
    g_bringup.usb_init_ok = USB_Init() ? 1U : 0U;
    SEGGER_RTT_printf(0, "USB init     : %s\r\n", g_bringup.usb_init_ok ? "OK" : "FAILED");

    /* After SystemClock_Config(): the ADC12 kernel clock is SYSCLK. */
    const bool sticks_ok = Sticks_Init();
    SEGGER_RTT_printf(0, "ADC init     : %s\r\n", sticks_ok ? "OK" : "FAILED");

    /* After SystemClock_Config(): the LED bit timing assumes TIM8 at 170MHz. */
    const bool leds_ok = RgbLed_Init();
    SEGGER_RTT_printf(0, "RGB LED init : %s\r\n", leds_ok ? "OK" : "FAILED");

    /* After SystemClock_Config(): the TIM7 prescaler is taken from PCLK1. */
    const bool enc_ok = Encoder_Init();
    SEGGER_RTT_printf(0, "Encoder init : %s\r\n", enc_ok ? "OK" : "FAILED");

    uint32_t last_toggle = HAL_GetTick();
    uint32_t last_report = last_toggle;
    uint32_t seconds     = 0U;

    while (1)
    {
        Keyscan_Task();
        USB_Task();
        Sticks_Task();
        RgbLed_Task();
        Encoder_Task();

        const uint32_t now         = HAL_GetTick();
        const uint32_t half_period = (g_bringup.error == BRINGUP_OK) ? BLINK_HALF_PERIOD_OK_MS : BLINK_HALF_PERIOD_ERR_MS;

        if ((now - last_toggle) >= half_period)
        {
            last_toggle = now;
            HAL_GPIO_TogglePin(USER_LED_GPIO_Port, USER_LED_Pin);
            g_bringup.blink_count++;
        }

        if ((now - last_report) >= 1000U)
        {
            last_report = now;
            seconds++;
            SEGGER_RTT_printf(0, "alive %u s, SYSCLK %u Hz, %s, USB %s\r\n", (unsigned) seconds, (unsigned) SystemCoreClock, Bringup_ErrorString(g_bringup.error),
                              g_bringup.usb_mounted ? (g_bringup.usb_suspended ? "suspended" : "mounted") : "not mounted");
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
    g_bringup.sysclk_hz     = SystemCoreClock;
    g_bringup.sysclk_source = (RCC->CFGR & RCC_CFGR_SWS) >> RCC_CFGR_SWS_Pos;
}

static const char* Bringup_ErrorString(BringupError error)
{
    switch (error)
    {
    case BRINGUP_OK:
        return "OK";
    case BRINGUP_ERR_HSE_NOT_READY:
        return "ERROR: HSE not ready";
    case BRINGUP_ERR_HSE_MEASURE_TIMEOUT:
        return "ERROR: HSE measurement timeout";
    case BRINGUP_ERR_HSE_FREQ_OUT_OF_RANGE:
        return "ERROR: HSE frequency out of range";
    case BRINGUP_ERR_PLL_CONFIG:
        return "ERROR: PLL configuration failed";
    case BRINGUP_ERR_CSS_DETECTED:
        return "ERROR: HSE failure detected by CSS";
    default:
        return "ERROR: unknown";
    }
}

/* Called from NMI_Handler when the clock security system detects an HSE failure. */
void HAL_RCC_CSSCallback(void)
{
    g_bringup.css_detected = 1U;
    g_bringup.error        = BRINGUP_ERR_CSS_DETECTED;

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
