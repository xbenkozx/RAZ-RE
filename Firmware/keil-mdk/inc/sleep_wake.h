/**
 * @file sleep_wake.h
 * @brief Sleep/Wake, SWD presence detection, and ultra-low-power STOP management for N32G031K8
 *
 * Incorporates stock XD0011V5 zero-backfeed pin shutdown, EXTI23 LPTIM wake,
 * 3-layer SWD programmer detection (DHCSR + PA13/PA14 pull probe + EXTI14 SWCLK wake),
 * and millisecond-accurate inactivity tracking via Button_GetTicks().
 */

#ifndef __SLEEP_WAKE_H__
#define __SLEEP_WAKE_H__

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Set to 1 to allow a rising edge on PA14 (SWCLK) to wake the MCU from STOP mode
 * when a remote programmer/ESP32 bridge idles Hi-Z and starts an upload. */
#define SLEEPWAKE_ALLOW_SWCLK_WAKE      1

/* Set to 1 to keep USB-charging sessions (PB1 == LOW) in light sleep instead of STOP */
#define SLEEPWAKE_PREVENT_STOP_ON_CHRG  0

extern void setup(void);

/**
 * @brief Initialize sleep/wake system, EXTI wake pins, and LPTIM
 * @param timeout_sec Inactivity timeout in seconds (0 = disabled)
 */
void SleepWake_Init(uint32_t timeout_sec);

/**
 * @brief Enable or update inactivity timeout (seconds; 0 disables)
 */
void SleepWake_EnableTimeout(uint32_t timeout_sec);

/**
 * @brief Disable automatic inactivity timeout
 */
void SleepWake_DisableTimeout(void);

/**
 * @brief Reset the inactivity timer (call on user activity)
 */
void SleepWake_ResetTimer(void);

/**
 * @brief Enter light sleep (display & backlight off, SWD/RAM/peripherals alive)
 */
void SleepWake_GoToSleep(void);

/**
 * @brief Check whether inactivity timeout has expired
 * @return true if timeout expired and device is currently awake
 */
bool SleepWake_CheckTimeout(void);

/**
 * @brief Check if device is currently in any sleep mode
 */
bool SleepWake_IsSleeping(void);

/**
 * @brief Wake from light sleep and restore display/backlight
 */
void SleepWake_WakeUp(void);

/**
 * @brief Get remaining seconds before inactivity timeout expires
 */
uint32_t SleepWake_GetTimeRemaining(void);

/**
 * @brief Check whether automatic inactivity timeout is currently enabled (timeout_sec > 0)
 */
bool SleepWake_IsTimeoutEnabled(void);

/**
 * @brief Configure EXTI3 (MIC) and EXTI7 (BUTTON) with AFIO mapping
 */
void SleepWake_InitExternalInterrupts(void);

/**
 * @brief Re-enable EXTI3 (MIC) and EXTI7 (BUTTON) preserving both-edge button trigger
 */
void SleepWake_EnableExternalInterrupts(void);

/**
 * @brief Disable EXTI3 and EXTI7 interrupts
 */
void SleepWake_DisableExternalInterrupts(void);

/**
 * @brief Check if button, mic, or SWCLK wake interrupt fired
 */
bool SleepWake_IsWakeInterruptTriggered(void);

/**
 * @brief Clear the wake interrupt flag
 */
void SleepWake_ClearWakeInterrupt(void);

/**
 * @brief Initialize LPTIM + EXTI23 for periodic wake-up from STOP mode
 * @param wake_interval_sec Interval in seconds (1..60s)
 */
void SleepWake_InitLPTIM(uint32_t wake_interval_sec);

/**
 * @brief Enter ultra-low power sleep:
 *        - Cuts LCD/Flash rail (PB4 HIGH), drives all SPI/LCD pins LOW (zero backfeed),
 *          and powers down ADC/timers.
 *        - If SWD programmer is detected, stays in SWD-safe Light Sleep (__WFI) for
 *          instant remote flashing.
 *        - Otherwise enters true STOP mode with LPTIM + Button + Mic (+ SWCLK) wake.
 */
void SleepWake_EnterUltraLowPower(void);

/**
 * @brief Check if LPTIM triggered the most recent wake
 */
bool SleepWake_IsLPTIMWake(void);

/**
 * @brief Detect if an SWD programmer/bridge is attached (active DHCSR or PA13/PA14 probe)
 */
bool SleepWake_IsSWDConnected(void);

/**
 * @brief Check if the most recent wake was triggered by an SWCLK (PA14) edge
 */
bool SleepWake_IsSWDWake(void);

/**
 * @brief Decide whether to stay awake and restore peripherals, or loop back into sleep
 * @return true if peripherals were restored and MCU should stay awake; false to re-sleep
 */
bool SleepWake_HandleUltraLowPowerWake(void);

/**
 * @brief Restore 48 MHz clocks, GPIOs, ADC, DMA, SPI Flash, LCD, PWM, and Button timer
 */
void SleepWake_RestoreFullPower(void);

/**
 * @brief Enable or disable debug mode (keeps SWD stop-domain hint active when connected)
 */
void SleepWake_SetDebugMode(bool enable);

/**
 * @brief Check if debug mode is enabled
 */
bool SleepWake_IsDebugMode(void);

#ifdef __cplusplus
}
#endif

#endif /* __SLEEP_WAKE_H__ */
