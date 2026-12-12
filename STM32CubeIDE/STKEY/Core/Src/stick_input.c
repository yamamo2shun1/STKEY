/**
 ******************************************************************************
 * @file    stick_input.c
 * @brief   STKEY: stick position -> 9 directions (keymap stick table index)
 *
 * Axes (measured on the board in the final mounting, both sticks alike):
 *   up = Y increases, right = X decreases.
 * So x = center X - X (right > 0) and y = Y - center Y (up > 0), in ADC
 * counts, with the rest position measured at start-up (sticks.c).
 *
 * Direction, as on C4NDY_STK (keyboard.c, controlJoySticks):
 * - Only when the stick is pushed far: radius > 0.90 of 2048 counts.
 * - Angle from the right (0 deg), counter-clockwise:
 *     right  -20 ..  20    up-right   25 ..  65    up    70 .. 110
 *     left   160 .. 200    up-left   115 .. 155    down  -100 .. -80
 *                          down-left -155 .. -115  down-right -65 .. -25
 *   Between these sectors there is no direction.
 * Changed for STKEY:
 * - Right / left are +-20 deg wide (C4NDY_STK: +-10 deg).
 * - Once a direction is on, it stays on down to radius 0.85 (no chatter at
 *   the edge of the radius).
 * - A new direction (or none) is taken after it has been seen for
 *   DIR_STABLE_MS, so passing quickly over another sector does not press
 *   its key.
 * The angle tests use tan() of the sector limits, so no libm is needed.
 ******************************************************************************
 */

#include "stick_input.h"

#include "main.h"
#include "sticks.h"

#define FULL_SCALE      2048.0f
#define RADIUS_ON       (0.90f * FULL_SCALE)
#define RADIUS_OFF      (0.85f * FULL_SCALE)
#define DIR_STABLE_MS   10U

/* tan() of the sector limits, angle a folded into 0 .. 90 deg */
#define TAN_20          0.36397f /* right / left: a < 20 */
#define TAN_25          0.46631f
#define TAN_65          2.14451f
#define TAN_70          2.74748f /* up:   a >= 70 */
#define TAN_80          5.67128f /* down: a >= 80 */

typedef struct
{
    StickChannel x;
    StickChannel y;
} StickAxes;

static const StickAxes axes[STICK_INPUT_COUNT] = {
    {STICK_J1_X, STICK_J1_Y},
    {STICK_J2_X, STICK_J2_Y},
};

static uint8_t direction[STICK_INPUT_COUNT] = {STICK_DIR_NONE, STICK_DIR_NONE};
static uint8_t candidate[STICK_INPUT_COUNT] = {STICK_DIR_NONE, STICK_DIR_NONE};
static uint32_t candidate_ms[STICK_INPUT_COUNT];

/* Direction for one sample; current = direction that is on now (radius hysteresis). */
static uint8_t classify(float x, float y, uint8_t current)
{
    float const r2    = (x * x) + (y * y);
    float const limit = (current == STICK_DIR_NONE) ? RADIUS_ON : RADIUS_OFF;
    if (r2 <= (limit * limit))
    {
        return STICK_DIR_NONE;
    }

    float const ax = (x >= 0.0f) ? x : -x;
    float const ay = (y >= 0.0f) ? y : -y;

    uint32_t row = 1U; /* 0 up, 1 middle, 2 down */
    uint32_t col = 1U; /* 0 left, 1 center, 2 right */

    if (ay < (ax * TAN_20))
    {
        col = (x > 0.0f) ? 2U : 0U; /* right / left */
    }
    else if ((ay >= (ax * TAN_25)) && (ay < (ax * TAN_65)))
    {
        row = (y > 0.0f) ? 0U : 2U; /* diagonals */
        col = (x > 0.0f) ? 2U : 0U;
    }
    else if ((y > 0.0f) && (ay >= (ax * TAN_70)))
    {
        row = 0U; /* up */
    }
    else if ((y < 0.0f) && (ay >= (ax * TAN_80)))
    {
        row = 2U; /* down */
    }
    else
    {
        return STICK_DIR_NONE; /* between sectors */
    }
    return (uint8_t) (row * 3U + col);
}

void StickInput_Task(void)
{
    static uint32_t last_ms = 0U;
    uint32_t const now      = HAL_GetTick();
    if ((now == last_ms) || !Sticks_CenterReady())
    {
        return;
    }
    last_ms = now;

    for (uint32_t i = 0; i < STICK_INPUT_COUNT; i++)
    {
        float const x = (float) Sticks_GetCenter(axes[i].x) - (float) Sticks_GetRaw(axes[i].x);
        float const y = (float) Sticks_GetRaw(axes[i].y) - (float) Sticks_GetCenter(axes[i].y);

        uint8_t const seen = classify(x, y, direction[i]);
        if (seen != candidate[i])
        {
            candidate[i]    = seen;
            candidate_ms[i] = now;
        }
        else if ((seen != direction[i]) && ((now - candidate_ms[i]) >= DIR_STABLE_MS))
        {
            direction[i] = seen;
        }
        g_stkey.stick_dir[i] = direction[i];
    }
}

uint8_t StickInput_GetDirection(uint32_t stick)
{
    return (stick < STICK_INPUT_COUNT) ? direction[stick] : STICK_DIR_NONE;
}

bool StickInput_GetPosition(uint32_t stick, int16_t* x, int16_t* y)
{
    *x = 0;
    *y = 0;
    if ((stick >= STICK_INPUT_COUNT) || !Sticks_CenterReady())
    {
        return false;
    }
    *x = (int16_t) ((int32_t) Sticks_GetCenter(axes[stick].x) - (int32_t) Sticks_GetRaw(axes[stick].x));
    *y = (int16_t) ((int32_t) Sticks_GetRaw(axes[stick].y) - (int32_t) Sticks_GetCenter(axes[stick].y));
    return true;
}
