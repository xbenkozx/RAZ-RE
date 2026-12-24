/**
 * @file pwm.c
 * @brief Glitch-free TIM3_CH1 (PA6) backlight PWM driver for N32G031K8
 */

#include "pwm.h"
#include "n32g031_tim.h"
#include "n32g031_rcc.h"
#include "n32g031_gpio.h"

/* PWM Hardware Configuration */
#define PWM_TIMER               TIM3
#define PWM_TIMER_CLK           RCC_APB1_PERIPH_TIM3
#define PWM_GPIO_PORT           GPIOA
#define PWM_GPIO_PIN            GPIO_PIN_6
#define PWM_GPIO_AF             GPIO_AF2_TIM3

#define PWM_SYSCLK_HZ           48000000UL
#define PWM_DEFAULT_FREQUENCY   1000UL
#define PWM_DEFAULT_DUTY_CYCLE  50U

/* Direct TIM3 EVTGEN register (+0x14) to immediately load PSC/AR shadow registers */
#define PWM_TIM_EVTGEN          (*(volatile uint16_t *)((uintptr_t)PWM_TIMER + 0x14UL))
#define PWM_RCC_CFG             (*(volatile uint32_t *)((uintptr_t)RCC + 0x04UL))

/* Static state */
static uint32_t g_pwm_frequency  = PWM_DEFAULT_FREQUENCY;
static uint8_t  g_pwm_duty_cycle = PWM_DEFAULT_DUTY_CYCLE;
static uint16_t g_pwm_period     = 0U;
static uint16_t g_pwm_pulse      = 0U;

/**
 * @brief Compute actual TIM3 clock from 48 MHz HCLK and RCC_CFG APB1 prescaler
 * On N32G031, if APB1 prescaler == 1 -> TIM3CLK = PCLK1, else TIM3CLK = 2 * PCLK1.
 */
static uint32_t PWM_GetTimerClockHz(void)
{
    uint32_t ppre1 = (PWM_RCC_CFG >> 8) & 0x07UL;

    switch (ppre1)
    {
        case 0x05UL: return PWM_SYSCLK_HZ / 2UL;  /* PCLK1 = HCLK/4  -> TIM3 = HCLK/2 (24 MHz) */
        case 0x06UL: return PWM_SYSCLK_HZ / 4UL;  /* PCLK1 = HCLK/8  -> TIM3 = HCLK/4 (12 MHz) */
        case 0x07UL: return PWM_SYSCLK_HZ / 8UL;  /* PCLK1 = HCLK/16 -> TIM3 = HCLK/8 (6 MHz)  */
        default:     return PWM_SYSCLK_HZ;        /* PCLK1 = HCLK/1 or /2 -> TIM3 = 48 MHz     */
    }
}

/**
 * @brief Compute optimal prescaler and 16-bit ARR for maximum duty resolution
 * Caps ARR at 65534 so (ARR + 1) fits cleanly in 16-bit CCDAT1 for glitch-free 100% duty.
 */
static void PWM_CalculateTimerValues(uint32_t frequency, uint16_t *prescaler, uint16_t *period)
{
    if (frequency == 0UL)
    {
        frequency = PWM_DEFAULT_FREQUENCY;
    }

    uint32_t timer_clock  = PWM_GetTimerClockHz();
    uint32_t total_ticks  = timer_clock / frequency;

    if (total_ticks < 2UL)
    {
        total_ticks = 2UL;
    }

    /* Minimum prescaler keeping period <= 65534 (so ARR + 1 <= 65535) */
    uint32_t psc = total_ticks / 65535UL;
    if (psc > 65535UL)
    {
        psc = 65535UL;
    }

    uint32_t arr = (total_ticks / (psc + 1UL));
    if (arr > 0UL)
    {
        arr -= 1UL;
    }
    if (arr > 65534UL)
    {
        arr = 65534UL;
    }
    if (arr < 1UL)
    {
        arr = 1UL;
    }

    *prescaler = (uint16_t)psc;
    *period    = (uint16_t)arr;
}

/**
 * @brief Convert 0-100% duty to PWM2 compare value (0 = OFF, ARR + 1 = 100% ON)
 */
static uint16_t PWM_DutyToCompare(uint8_t duty_cycle, uint16_t period)
{
    if (duty_cycle == 0U)
    {
        return 0U;
    }
    if (duty_cycle >= 100U)
    {
        /* Mirrors stock CCDAT1 = 4001 for ARR = 4000: keeps output continuously active */
        return (uint16_t)(period + 1U);
    }

    return (uint16_t)((((uint32_t)period + 1UL) * (uint32_t)duty_cycle) / 100UL);
}

/**
 * @brief Initialize TIM3_CH1 PWM on PA6 (LCD backlight)
 */
void PWM_Init(uint32_t frequency)
{
    GPIO_InitType GPIO_InitStructure;
    uint16_t prescaler, period;

    if (frequency == 0UL)
    {
        frequency = PWM_DEFAULT_FREQUENCY;
    }
    g_pwm_frequency = frequency;

    RCC_EnableAPB1PeriphClk(PWM_TIMER_CLK, ENABLE);
    RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_GPIOA | RCC_APB2_PERIPH_AFIO, ENABLE);

    /* Configure PA6 as AF2 push-pull (TIM3_CH1) */
    GPIO_InitStruct(&GPIO_InitStructure);
    GPIO_InitStructure.Pin            = PWM_GPIO_PIN;
    GPIO_InitStructure.GPIO_Mode      = GPIO_MODE_AF_PP;
    GPIO_InitStructure.GPIO_Alternate = PWM_GPIO_AF;
    GPIO_InitStructure.GPIO_Current   = GPIO_DC_HIGH;
    GPIO_InitPeripheral(PWM_GPIO_PORT, &GPIO_InitStructure);

    PWM_CalculateTimerValues(frequency, &prescaler, &period);
    g_pwm_period     = period;
    g_pwm_duty_cycle = PWM_DEFAULT_DUTY_CYCLE;
    g_pwm_pulse      = PWM_DutyToCompare(g_pwm_duty_cycle, period);

    /* Stop counter while configuring */
    PWM_TIMER->CTRL1 &= ~0x0001U;

    /* Set prescaler, auto-reload, and initial compare */
    PWM_TIMER->PSC    = prescaler;
    PWM_TIMER->AR     = period;
    PWM_TIMER->CCDAT1 = g_pwm_pulse;

    /* CC1SEL = 00 (output), OC1PEN = 1 (preload enable, bit 3), OC1M = 111 (PWM2, bits 6:4) */
    PWM_TIMER->CCMOD1 = (PWM_TIMER->CCMOD1 & ~0x00FFU) | 0x0078U;

    /* Enable CH1 output (CC1E = 1) with CC1P = 0 (active-LOW backlight in PWM2) */
    PWM_TIMER->CCEN = (PWM_TIMER->CCEN & ~0x0002U) | 0x0001U;

    /* Enable ARR preload (ARPEN = bit 7) and force immediate shadow load via UG */
    PWM_TIMER->CTRL1 |= 0x0080U;
    PWM_TIM_EVTGEN    = 0x0001U;

    /* Start TIM3 counter */
    PWM_TIMER->CTRL1 |= 0x0001U;
}

/**
 * @brief Set PWM duty cycle (0-100%)
 */
void PWM_SetDutyCycle(uint8_t duty_cycle)
{
    if (duty_cycle > 100U)
    {
        duty_cycle = 100U;
    }

    g_pwm_duty_cycle  = duty_cycle;
    g_pwm_pulse       = PWM_DutyToCompare(duty_cycle, g_pwm_period);
    PWM_TIMER->CCDAT1 = g_pwm_pulse;
}

/**
 * @brief Change PWM frequency at runtime
 */
void PWM_SetFrequency(uint32_t frequency)
{
    uint16_t prescaler, period;

    if (frequency == 0UL)
    {
        return;
    }

    g_pwm_frequency = frequency;
    PWM_CalculateTimerValues(frequency, &prescaler, &period);

    PWM_TIMER->CTRL1 &= ~0x0001U;
    g_pwm_period      = period;
    g_pwm_pulse       = PWM_DutyToCompare(g_pwm_duty_cycle, period);

    PWM_TIMER->PSC    = prescaler;
    PWM_TIMER->AR     = period;
    PWM_TIMER->CCDAT1 = g_pwm_pulse;
    PWM_TIM_EVTGEN    = 0x0001U; /* Immediately latch new PSC & AR */
    PWM_TIMER->CTRL1 |= 0x0001U;
}

uint8_t PWM_GetDutyCycle(void)
{
    return g_pwm_duty_cycle;
}

uint32_t PWM_GetFrequency(void)
{
    return g_pwm_frequency;
}

/**
 * @brief Enable or cleanly disable PWM output without freezing PA6 stuck ON
 */
void PWM_Enable(uint8_t enable)
{
    if (enable)
    {
        PWM_TIMER->CCDAT1 = PWM_DutyToCompare(g_pwm_duty_cycle, g_pwm_period);
        PWM_TIM_EVTGEN    = 0x0001U;
        TIM_Enable(PWM_TIMER, ENABLE);
    }
    else
    {
        /* Force inactive/HIGH (backlight OFF) before halting counter */
        PWM_TIMER->CCDAT1 = 0U;
        PWM_TIM_EVTGEN    = 0x0001U;
        TIM_Enable(PWM_TIMER, DISABLE);
    }
}

/**
 * @brief Smoothly fade backlight brightness toward target_duty
 */
bool PWM_FadeStep(uint8_t target_duty, uint8_t step)
{
    if (target_duty > 100U) target_duty = 100U;
    if (step == 0U)         step        = 1U;

    if (g_pwm_duty_cycle == target_duty)
    {
        return true;
    }

    if (g_pwm_duty_cycle > target_duty)
    {
        uint8_t diff = (uint8_t)(g_pwm_duty_cycle - target_duty);
        PWM_SetDutyCycle((diff <= step) ? target_duty : (uint8_t)(g_pwm_duty_cycle - step));
    }
    else
    {
        uint8_t diff = (uint8_t)(target_duty - g_pwm_duty_cycle);
        PWM_SetDutyCycle((diff <= step) ? target_duty : (uint8_t)(g_pwm_duty_cycle + step));
    }

    return (g_pwm_duty_cycle == target_duty);
}
