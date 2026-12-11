/**
 ******************************************************************************
 * @file    keyscan.c
 * @brief   STKEY bring-up: key matrix scan (74HC164 rows, 74HC165 x3 chain)
 *
 * Hardware (KiCad STKEY, IC / ENCODER sheets):
 * - Rows QA..QD = U4 (74HC164) Q0..Q3, active low. DSA = 164_A (PC14),
 *   DSB = VCC, CP = 164_CLK (PC13). Q4..Q7 are not connected.
 * - Key: column (10k pull-up) -> switch -> 1N4148 anode, cathode -> row.
 *   100nF across each switch.
 * - Columns Q0..Q7 = U1 (74HC165) D0..D7, Q0_2 / Q1_2 = U2 D0 / D1,
 *   ENC1..4_SW (10k pull-up) = U3 D0..D3.
 * - Chain: U3 Q7 -> U2 DS, U2 Q7 -> U1 DS, U1 Q7 = 165_QH (PB9).
 *   PL = 165_SL (PB7), CP = 165_CLK (PC15). First bit out is U1 D7.
 * - U2 D2..D7 and U3 D4..D7 are unconnected (floating) and ignored here.
 *
 * Timing:
 * - One row is read per 1ms tick and the next row is selected right after,
 *   so every row settles for ~1ms before it is latched (column RC is
 *   10k x 100nF = 1ms), like C4NDY_STK.
 * - PC13..PC15 are in the backup power domain (low drive, <= 2MHz), so the
 *   shift clocks are kept around 500kHz.
 ******************************************************************************
 */

#include "keyscan.h"

#include "SEGGER_RTT.h"
#include "main.h"

#define HC164_CLK_Pin       GPIO_PIN_13
#define HC164_CLK_GPIO_Port GPIOC
#define HC164_A_Pin         GPIO_PIN_14
#define HC164_A_GPIO_Port   GPIOC
#define HC165_CLK_Pin       GPIO_PIN_15
#define HC165_CLK_GPIO_Port GPIOC
#define HC165_SL_Pin        GPIO_PIN_7
#define HC165_SL_GPIO_Port  GPIOB
#define HC165_QH_Pin        GPIO_PIN_9
#define HC165_QH_GPIO_Port  GPIOB

#define KEYSCAN_MAGIC        0x4B534341UL /* "KSCA" */
#define CHAIN_BITS           24U
#define EDGE_DELAY_NS        1000U /* half period of the shift clocks */
#define DEBOUNCE_SCANS       2U    /* identical reads of a row before accepting (4ms per full scan) */

/* Chain value bit positions (MSB first: bit23 = U1 D7 ... bit0 = U3 D0) */
#define CHAIN_BIT_U1(d)      (16U + (d))
#define CHAIN_BIT_U2(d)      (8U + (d))
#define CHAIN_BIT_U3(d)      (0U + (d))

volatile KeyscanStatus g_keyscan;

static uint32_t current_row;
static uint16_t candidate[KEYSCAN_ROWS];
static uint8_t candidate_count[KEYSCAN_ROWS];
static uint8_t enc_candidate;
static uint8_t enc_candidate_count;

/*
 * Busy wait measured with the SysTick down-counter (HCLK, reload = 1ms).
 * The DWT cycle counter is not used: a debugger may clear DEMCR.TRCENA when
 * it detaches, which stops CYCCNT and would hang the wait.
 */
static void delay_ns(uint32_t ns)
{
    uint32_t const reload = SysTick->LOAD + 1U;
    uint32_t remaining    = (uint32_t) (((uint64_t) SystemCoreClock * ns) / 1000000000ULL) + 1U;
    uint32_t previous     = SysTick->VAL;

    while (1)
    {
        uint32_t const current = SysTick->VAL;
        uint32_t const elapsed = (previous >= current) ? (previous - current) : (previous + reload - current);
        if (elapsed >= remaining)
        {
            break;
        }
        remaining -= elapsed;
        previous = current;
    }
}

static void hc164_clock(void)
{
    delay_ns(EDGE_DELAY_NS);
    HAL_GPIO_WritePin(HC164_CLK_GPIO_Port, HC164_CLK_Pin, GPIO_PIN_SET);
    delay_ns(EDGE_DELAY_NS);
    HAL_GPIO_WritePin(HC164_CLK_GPIO_Port, HC164_CLK_Pin, GPIO_PIN_RESET);
}

/* Select a row: row 0 shifts a 0 into QA, rows 1..3 shift it on to QB..QD. */
static void select_row(uint32_t row)
{
    HAL_GPIO_WritePin(HC164_A_GPIO_Port, HC164_A_Pin, (row == 0U) ? GPIO_PIN_RESET : GPIO_PIN_SET);
    hc164_clock();
    HAL_GPIO_WritePin(HC164_A_GPIO_Port, HC164_A_Pin, GPIO_PIN_SET);
}

/* Latch D0..D7 of U1..U3 and shift out 24 bits, first bit = U1 D7. */
static uint32_t read_chain(void)
{
    HAL_GPIO_WritePin(HC165_SL_GPIO_Port, HC165_SL_Pin, GPIO_PIN_RESET);
    delay_ns(EDGE_DELAY_NS);
    HAL_GPIO_WritePin(HC165_SL_GPIO_Port, HC165_SL_Pin, GPIO_PIN_SET);
    delay_ns(EDGE_DELAY_NS);

    uint32_t value = 0U;
    for (uint32_t i = 0; i < CHAIN_BITS; i++)
    {
        value = (value << 1) | ((HAL_GPIO_ReadPin(HC165_QH_GPIO_Port, HC165_QH_Pin) == GPIO_PIN_SET) ? 1U : 0U);

        HAL_GPIO_WritePin(HC165_CLK_GPIO_Port, HC165_CLK_Pin, GPIO_PIN_SET);
        delay_ns(EDGE_DELAY_NS);
        HAL_GPIO_WritePin(HC165_CLK_GPIO_Port, HC165_CLK_Pin, GPIO_PIN_RESET);
        delay_ns(EDGE_DELAY_NS);
    }
    return value;
}

/* Columns 0..7 = U1 D0..D7, column 8 = U2 D0 (Q0_2), column 9 = U2 D1 (Q1_2). Active low. */
static uint16_t decode_keys(uint32_t chain)
{
    uint16_t keys = 0U;
    for (uint32_t col = 0; col < 8U; col++)
    {
        if ((chain & (1UL << CHAIN_BIT_U1(col))) == 0U)
        {
            keys |= (uint16_t) (1U << col);
        }
    }
    if ((chain & (1UL << CHAIN_BIT_U2(0))) == 0U)
    {
        keys |= (uint16_t) (1U << 8);
    }
    if ((chain & (1UL << CHAIN_BIT_U2(1))) == 0U)
    {
        keys |= (uint16_t) (1U << 9);
    }
    return keys;
}

/* ENC1..4_SW = U3 D0..D3. Active low. */
static uint8_t decode_enc_sw(uint32_t chain)
{
    uint8_t sw = 0U;
    for (uint32_t n = 0; n < KEYSCAN_ENC_SWS; n++)
    {
        if ((chain & (1UL << CHAIN_BIT_U3(n))) == 0U)
        {
            sw |= (uint8_t) (1U << n);
        }
    }
    return sw;
}

bool Keyscan_KeyExists(uint32_t row, uint32_t col)
{
    if ((row >= KEYSCAN_ROWS) || (col >= KEYSCAN_COLS))
    {
        return false;
    }
    /* SW35 / SW36 (row 4, columns 5 / 6) do not exist: 38 keys in total. */
    return !((row == 3U) && ((col == 4U) || (col == 5U)));
}

/* Schematic reference: SW(row * 10 + col + 1). */
static unsigned key_ref(uint32_t row, uint32_t col)
{
    return (unsigned) (row * KEYSCAN_COLS + col + 1U);
}

static void apply_row(uint32_t row, uint16_t keys)
{
    uint16_t const previous = (uint16_t) g_keyscan.keys[row];
    uint16_t const changed  = previous ^ keys;

    for (uint32_t col = 0; col < KEYSCAN_COLS; col++)
    {
        uint16_t const bit = (uint16_t) (1U << col);
        if ((changed & bit) == 0U)
        {
            continue;
        }

        bool const down = (keys & bit) != 0U;
        if (!Keyscan_KeyExists(row, col))
        {
            if (down)
            {
                g_keyscan.unexpected++;
                SEGGER_RTT_printf(0, "UNEXPECTED press at row %u col %u (no switch)\r\n", (unsigned) (row + 1U), (unsigned) (col + 1U));
            }
            continue;
        }

        if (down && ((g_keyscan.seen[row] & bit) == 0U))
        {
            g_keyscan.seen[row] |= bit;
            g_keyscan.seen_count++;
        }
        SEGGER_RTT_printf(0, "SW%u %s (row %u, col %u), seen %u/38\r\n", key_ref(row, col), down ? "down" : "up", (unsigned) (row + 1U), (unsigned) (col + 1U),
                          (unsigned) g_keyscan.seen_count);
    }

    g_keyscan.keys[row] = keys;
}

static void apply_enc_sw(uint8_t sw)
{
    uint8_t const changed = (uint8_t) (g_keyscan.enc_sw ^ sw);
    for (uint32_t n = 0; n < KEYSCAN_ENC_SWS; n++)
    {
        uint8_t const bit = (uint8_t) (1U << n);
        if ((changed & bit) != 0U)
        {
            bool const down = (sw & bit) != 0U;
            if (down)
            {
                g_keyscan.enc_sw_seen |= bit;
            }
            SEGGER_RTT_printf(0, "ENC%u_SW %s\r\n", (unsigned) (n + 1U), down ? "down" : "up");
        }
    }
    g_keyscan.enc_sw = sw;
}

void Keyscan_Init(void)
{
    GPIO_InitTypeDef gpio = {0};

    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    HAL_GPIO_WritePin(HC164_CLK_GPIO_Port, HC164_CLK_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(HC164_A_GPIO_Port, HC164_A_Pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(HC165_CLK_GPIO_Port, HC165_CLK_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(HC165_SL_GPIO_Port, HC165_SL_Pin, GPIO_PIN_SET);

    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_LOW;
    gpio.Pin   = HC164_CLK_Pin | HC164_A_Pin | HC165_CLK_Pin;
    HAL_GPIO_Init(GPIOC, &gpio);
    gpio.Pin = HC165_SL_Pin;
    HAL_GPIO_Init(GPIOB, &gpio);

    gpio.Mode = GPIO_MODE_INPUT;
    gpio.Pin  = HC165_QH_Pin;
    HAL_GPIO_Init(HC165_QH_GPIO_Port, &gpio);

    /* Deselect all rows (shift 1 into all 8 outputs), then select row 0. */
    for (uint32_t i = 0; i < 8U; i++)
    {
        hc164_clock();
    }
    current_row = 0U;
    select_row(current_row);

    g_keyscan.magic = KEYSCAN_MAGIC;
}

void Keyscan_Task(void)
{
    static uint32_t last_ms = 0U;
    uint32_t const now      = HAL_GetTick();
    if (now == last_ms)
    {
        return;
    }
    last_ms = now;

    /* The current row has been selected since the previous tick. */
    uint32_t const row   = current_row;
    uint32_t const chain = read_chain();

    current_row = (current_row + 1U) % KEYSCAN_ROWS;
    select_row(current_row);

    g_keyscan.raw[row] = chain;

    uint16_t const keys = decode_keys(chain);
    if (keys == candidate[row])
    {
        if (candidate_count[row] < DEBOUNCE_SCANS)
        {
            candidate_count[row]++;
        }
    }
    else
    {
        candidate[row]       = keys;
        candidate_count[row] = 1U;
    }
    if ((candidate_count[row] >= DEBOUNCE_SCANS) && (candidate[row] != (uint16_t) g_keyscan.keys[row]))
    {
        apply_row(row, candidate[row]);
    }

    /* Encoder push switches do not depend on the row: debounce over 4 reads. */
    uint8_t const enc = decode_enc_sw(chain);
    if (enc == enc_candidate)
    {
        if (enc_candidate_count < KEYSCAN_ROWS)
        {
            enc_candidate_count++;
        }
    }
    else
    {
        enc_candidate       = enc;
        enc_candidate_count = 1U;
    }
    if ((enc_candidate_count >= KEYSCAN_ROWS) && (enc_candidate != (uint8_t) g_keyscan.enc_sw))
    {
        apply_enc_sw(enc_candidate);
    }

    if (row == (KEYSCAN_ROWS - 1U))
    {
        g_keyscan.scan_count++;
    }
}

uint16_t Keyscan_GetRow(uint32_t row)
{
    return (row < KEYSCAN_ROWS) ? (uint16_t) g_keyscan.keys[row] : 0U;
}
