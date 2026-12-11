/**
 ******************************************************************************
 * @file    keyscan.h
 * @brief   STKEY bring-up: key matrix scan (74HC164 rows, 74HC165 x3 chain)
 ******************************************************************************
 */

#ifndef KEYSCAN_H_
#define KEYSCAN_H_

#ifdef __cplusplus
extern "C"
{
#endif

#include <stdbool.h>
#include <stdint.h>

#define KEYSCAN_ROWS    4U
#define KEYSCAN_COLS    10U
#define KEYSCAN_ENC_SWS 4U

    /* Inspect this structure from the debugger (symbol g_keyscan). Bit = 1 means pressed. */
    typedef struct
    {
        uint32_t magic;                /* 0x4B534341 ("KSCA") once initialised */
        uint32_t scan_count;           /* completed full scans (all 4 rows) */
        uint32_t raw[KEYSCAN_ROWS];    /* last 24-bit chain value per row (U1 D7 .. U3 D0, active low) */
        uint32_t keys[KEYSCAN_ROWS];   /* debounced key state per row, bit n = column n */
        uint32_t seen[KEYSCAN_ROWS];   /* keys pressed at least once since reset */
        uint32_t enc_sw;               /* debounced encoder push switches, bit n = ENC(n+1)_SW */
        uint32_t enc_sw_seen;          /* encoder push switches pressed at least once */
        uint32_t seen_count;           /* number of distinct keys in seen[] (38 when all are done) */
        uint32_t unexpected;           /* presses detected at positions without a switch */
    } KeyscanStatus;

    extern volatile KeyscanStatus g_keyscan;

    void Keyscan_Init(void);

    /* Call from the main loop: reads one row per 1ms tick. */
    void Keyscan_Task(void);

    /* Debounced state of one row (bit n = column n pressed). */
    uint16_t Keyscan_GetRow(uint32_t row);

    /* True when a switch exists at (row, col). */
    bool Keyscan_KeyExists(uint32_t row, uint32_t col);

#ifdef __cplusplus
}
#endif

#endif /* KEYSCAN_H_ */
