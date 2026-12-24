/**
 * @file mosfet_pwm.h
 * @brief Independent dual-channel MOSFET PWM driver for N32G031K8
 *
 * Hardware mapping (matches stock XD0011V5 board):
 *   Channel 1 (MOSFET_CH_1 / TV1): PA5 -> AF3 (TIM8_CH1), active-HIGH
 *   Channel 2 (MOSFET_CH_2 / TV2): PB8 -> AF5 (TIM1_CH3), active-HIGH
 *
 * Supports independent frequency (10 Hz .. 100 kHz) and glitch-free 0..100% duty
 * cycle per channel, and automatically implements SerialRPC_OnPwmCommand() for `!PWM`.
 */

#ifndef __MOSFET_PWM_H__
#define __MOSFET_PWM_H__

#include <stdint.h>
#include <stdbool.h>
#include "n32g031.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MOSFET_CH_ALL           0U
#define MOSFET_CH_1             1U   /* PA5 / TV1 (TIM8_CH1) */
#define MOSFET_CH_2             2U   /* PB8 / TV2 (TIM1_CH3) */

#define MOSFET_PWM_DEFAULT_HZ   20000UL
#define MOSFET_PWM_MIN_HZ       10UL
#define MOSFET_PWM_MAX_HZ       100000UL

/**
 * @brief Initialize TIM8 (PA5) and TIM1 (PB8) at default frequency with 0% duty (OFF)
 */
void MosfetPWM_Init(void);

/**
 * @brief Configure frequency and duty cycle for a MOSFET channel
 * @param ch       MOSFET_CH_1 (PA5), MOSFET_CH_2 (PB8), or MOSFET_CH_ALL (both)
 * @param freq_hz  PWM frequency in Hz (10..100000), or 0 to keep current frequency
 * @param duty_pct Duty cycle percentage (0..100)
 * @return true on success, false if channel or frequency is out of range
 */
bool MosfetPWM_Set(uint8_t ch, uint32_t freq_hz, uint8_t duty_pct);

/**
 * @brief Update duty cycle (0..100%) without disturbing the running frequency
 */
bool MosfetPWM_SetDuty(uint8_t ch, uint8_t duty_pct);

/**
 * @brief Immediately shut both MOSFET outputs OFF (0% duty, MOEN disabled)
 * @note Safe to call before entering STOP mode or on fault detection
 */
void MosfetPWM_AllOff(void);

/**
 * @brief Query current channel settings
 */
uint32_t MosfetPWM_GetFrequency(uint8_t ch);
uint8_t  MosfetPWM_GetDuty(uint8_t ch);
bool     MosfetPWM_IsActive(uint8_t ch);

#ifdef __cplusplus
}
#endif

#endif /* __MOSFET_PWM_H__ */
