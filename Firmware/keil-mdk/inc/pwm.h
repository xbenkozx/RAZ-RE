/**
 * @file pwm.h
 * @brief PWM (Pulse Width Modulation) library for N32G031K8
 *
 * Controls the active-LOW LCD backlight on PA6 (TIM3_CH1) using PWM Mode 2
 * (matching stock XD0011V5 polarity: CCDAT1 = 0 -> OFF, CCDAT1 = ARR + 1 -> 100% ON).
 */

#ifndef __PWM_H__
#define __PWM_H__

#include <stdint.h>
#include <stdbool.h>
#include "n32g031.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize PWM on LCD backlight pin (PA6 - TIM3_CH1)
 * @param frequency Desired PWM frequency in Hz (e.g. 1000..25000 Hz)
 * @note Must be called before any other PWM functions
 */
void PWM_Init(uint32_t frequency);

/**
 * @brief Set PWM duty cycle
 * @param duty_cycle Duty cycle as percentage (0-100)
 *        0 = always off, 100 = always on (glitch-free ARR + 1 compare)
 */
void PWM_SetDutyCycle(uint8_t duty_cycle);

/**
 * @brief Change PWM frequency at runtime while preserving current duty cycle
 * @param frequency New frequency in Hz
 */
void PWM_SetFrequency(uint32_t frequency);

/**
 * @brief Get current duty cycle (0-100)
 */
uint8_t PWM_GetDutyCycle(void);

/**
 * @brief Get current frequency in Hz
 */
uint32_t PWM_GetFrequency(void);

/**
 * @brief Enable or cleanly disable PWM output
 * @param enable 1 to enable (restores saved duty), 0 to force backlight OFF and stop TIM3
 */
void PWM_Enable(uint8_t enable);

/**
 * @brief Step duty cycle toward a target brightness (stock backlight_fade_update style)
 * @param target_duty Target brightness percentage (0-100)
 * @param step        Maximum percentage change per call (e.g. 1..5)
 * @return true once current duty equals target_duty, false while still fading
 */
bool PWM_FadeStep(uint8_t target_duty, uint8_t step);

#ifdef __cplusplus
}
#endif

#endif /* __PWM_H__ */
