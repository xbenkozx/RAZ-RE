/**
 * @file button.h
 * @brief Debounced button timing, live hold detection, and multi-click handler using TIM6
 *
 * Combines 1ms TIM6 polled hardware timestamping with stock-firmware-style press/release
 * debouncing, live latched hold thresholds, and a multi-click window:
 * - Short press      : released between BUTTON_DEBOUNCE_MS and BUTTON_SHORT_PRESS_MS
 * - Long press       : fires live once held >= BUTTON_LONG_PRESS_MS
 * - Very long press  : fires live once held >= BUTTON_VERY_LONG_PRESS_MS
 * - Multi-click      : counts rapid short presses within BUTTON_MULTICLICK_WINDOW_MS
 * - Wakeup hold      : suppresses false short press when releasing a wakeup hold
 */

#ifndef __BUTTON_H__
#define __BUTTON_H__

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Button press states / actions
 */
typedef enum {
    BUTTON_STATE_NONE = 0,           /* No pending action */
    BUTTON_STATE_RELEASED,           /* Button released */
    BUTTON_STATE_PRESSED,            /* Button currently held (debounced) */
    BUTTON_STATE_SHORT_PRESS,        /* Short press completed on release */
    BUTTON_STATE_LONG_PRESS,         /* Long press threshold reached while held */
    BUTTON_STATE_VERY_LONG_PRESS     /* Very long press threshold reached while held */
} ButtonState_t;

/**
 * @brief Button timing thresholds (milliseconds)
 *
 * Defaults match the stock XD0011V5 firmware feel (500ms long, 5000ms very long).
 * Adjust BUTTON_LONG_PRESS_MS / BUTTON_VERY_LONG_PRESS_MS as desired;
 * no dead zone exists even if BUTTON_SHORT_PRESS_MS < BUTTON_LONG_PRESS_MS.
 */
#define BUTTON_DEBOUNCE_MS           30U         /* Press & release settle time (ms) */
#define BUTTON_SHORT_PRESS_MS        500U        /* Max duration for a short press (ms) */
#define BUTTON_LONG_PRESS_MS         500U        /* Hold time to trigger LONG_PRESS live (ms) */
#define BUTTON_VERY_LONG_PRESS_MS    5000U       /* Hold time to trigger VERY_LONG_PRESS live (ms) */
#define BUTTON_MULTICLICK_WINDOW_MS  500U        /* Max gap between clicks in a multi-click (ms) */
#define BUTTON_MULTICLICK_MAX        10U         /* Auto-finalize multi-click at 10 clicks */

/**
 * @brief Button handler state structure
 */
typedef struct {
    uint32_t press_start_time;       /* Monotonic ms timestamp when press began */
    uint32_t press_duration;         /* Finalized duration of last completed press (ms) */
    uint32_t release_start_time;     /* Monotonic ms timestamp when pin first went HIGH */
    uint32_t last_click_time;        /* Monotonic ms timestamp of last short click */
    ButtonState_t last_action;       /* Latched action for main loop consumption */
    uint8_t click_count;             /* In-progress multi-click count */
    uint8_t completed_clicks;        /* Finalized multi-click count ready to read */
    bool is_pressed;                 /* Debounced physical button state */
    bool raw_pressed;                /* Active press cycle (including debounce windows) */
    bool release_pending;            /* Pin went HIGH; awaiting BUTTON_DEBOUNCE_MS settle */
    bool long_triggered;             /* One-shot latch: LONG_PRESS already fired this hold */
    bool very_long_triggered;        /* One-shot latch: VERY_LONG_PRESS already fired this hold */
    bool pressed_on_wakeup;          /* Button was held during system wakeup */
    bool ignore_until_release;       /* Suppresses short-press emission on wakeup release */
} ButtonHandler_t;

/**
 * @brief Initialize TIM6 (1ms polled free-running counter) and button state machine
 */
void Button_Init(void);

/**
 * @brief Advance debouncing, live hold thresholds, and multi-click timeout
 * Call regularly in the main loop.
 */
void Button_Update(void);

/**
 * @brief Get the last detected button action
 */
ButtonState_t Button_GetLastAction(void);

/**
 * @brief Clear the last action flag after handling it
 */
void Button_ClearAction(void);

/**
 * @brief Get current hold duration (if pressed) or last completed press duration (ms)
 */
uint32_t Button_GetPressDuration(void);

/**
 * @brief Check if button is currently pressed (checks debounced state and live pin)
 */
bool Button_IsPressed(void);

/**
 * @brief Check if button was held during wakeup
 */
bool Button_WasPressedOnWakeup(void);

/**
 * @brief Mark button as held on wakeup (suppresses false short-press on release)
 */
void Button_SetPressedOnWakeup(void);

/**
 * @brief Clear the "pressed on wakeup" flag
 */
void Button_ClearPressedOnWakeup(void);

/**
 * @brief Get finalized multi-click count (0 if none ready, 1..10 once window expires)
 */
uint8_t Button_GetMultiClickCount(void);

/**
 * @brief Clear the finalized multi-click count after handling it
 */
void Button_ClearMultiClickCount(void);

/**
 * @brief Get monotonic 32-bit millisecond tick count derived from TIM6
 */
uint32_t Button_GetTicks(void);

/**
 * @brief EXTI7 falling-edge hook (button pressed, PA7 active LOW)
 */
void Button_HandlePressInterrupt(void);

/**
 * @brief EXTI7 rising-edge hook (button released, PA7 HIGH)
 */
void Button_HandleReleaseInterrupt(void);

#ifdef __cplusplus
}
#endif

#endif /* __BUTTON_H__ */
