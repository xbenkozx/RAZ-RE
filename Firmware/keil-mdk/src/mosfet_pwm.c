/**
 * @file mosfet_pwm.c
 * @brief Independent TIM8 (PA5) and TIM1 (PB8) high-side MOSFET PWM driver
 */

#include "mosfet_pwm.h"
#include "serial_rpc.h"
#include "n32g031_rcc.h"
#include "n32g031_gpio.h"
#include "n32g031_tim.h"

/* Verified stock XD0011V5 AF assignments */
#ifndef GPIO_AF3_TIM8
  #define GPIO_AF3_TIM8         ((uint8_t)0x03U)
#endif
#ifndef GPIO_AF5_TIM1
  #define GPIO_AF5_TIM1         ((uint8_t)0x05U)
#endif

#define MOSFET_SYSCLK_HZ        48000000UL

typedef struct {
    uint32_t freq_hz;
    uint16_t period;
    uint8_t  duty_pct;
    bool     initialized;
} MosfetChState_t;

static MosfetChState_t s_ch[2] = {
    { MOSFET_PWM_DEFAULT_HZ, 0U, 0U, false }, /* Index 0 -> CH1 (PA5 / TIM8) */
    { MOSFET_PWM_DEFAULT_HZ, 0U, 0U, false }  /* Index 1 -> CH2 (PB8 / TIM1) */
};

/**
 * @brief Derive actual APB2 timer clock (TIM1/TIM8) from 48 MHz HCLK and RCC->CFG PPRE2
 * On N32G031: PPRE2 == /1 or /2 -> TIMxCLK = 48 MHz; /4 -> 24 MHz; /8 -> 12 MHz; /16 -> 6 MHz.
 */
static uint32_t mosfet_get_apb2_tim_clk_hz(void)
{
    uint32_t ppre2 = (RCC->CFG >> 11) & 0x07UL;

    switch (ppre2)
    {
        case 0x05UL: return MOSFET_SYSCLK_HZ / 2UL;
        case 0x06UL: return MOSFET_SYSCLK_HZ / 4UL;
        case 0x07UL: return MOSFET_SYSCLK_HZ / 8UL;
        default:     return MOSFET_SYSCLK_HZ;
    }
}

/**
 * @brief Calculate minimum prescaler and 16-bit ARR for maximum duty resolution
 * Caps ARR at 65534 so (ARR + 1) fits in 16-bit CCR for glitch-free 100% duty.
 */
static void mosfet_calc_timings(uint32_t freq_hz, uint16_t *prescaler, uint16_t *period)
{
    uint32_t tim_clk     = mosfet_get_apb2_tim_clk_hz();
    uint32_t total_ticks = tim_clk / freq_hz;

    if (total_ticks < 2UL)
    {
        total_ticks = 2UL;
    }

    uint32_t psc = total_ticks / 65535UL;
    if (psc > 65535UL)
    {
        psc = 65535UL;
    }

    uint32_t arr = total_ticks / (psc + 1UL);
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
 * @brief Convert 0..100% duty to PWM1 active-HIGH compare value (0 = OFF, ARR + 1 = 100% ON)
 */
static uint16_t mosfet_duty_to_ccr(uint8_t duty_pct, uint16_t period)
{
    if (duty_pct == 0U)
    {
        return 0U;
    }
    if (duty_pct >= 100U)
    {
        return (uint16_t)(period + 1U);
    }

    return (uint16_t)((((uint32_t)period + 1UL) * (uint32_t)duty_pct + 50UL) / 100UL);
}

/**
 * @brief Initialize a single advanced timer channel (idx 0 = TIM8_CH1/PA5, idx 1 = TIM1_CH3/PB8)
 */
static void mosfet_init_single(uint8_t idx, uint32_t freq_hz)
{
    GPIO_InitType        gpio_init;
    TIM_TimeBaseInitType tb_init;
    OCInitType           oc_init;
    uint16_t             psc, arr;

    TIM_Module *tim = (idx == 0U) ? TIM8 : TIM1;

    mosfet_calc_timings(freq_hz, &psc, &arr);

    /* 1. Enable GPIO, AFIO, and advanced timer APB2 clocks */
    if (idx == 0U)
    {
        RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_GPIOA | RCC_APB2_PERIPH_AFIO |
                                RCC_APB2_PERIPH_TIM8, ENABLE);
    }
    else
    {
        RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_GPIOB | RCC_APB2_PERIPH_AFIO |
                                RCC_APB2_PERIPH_TIM1, ENABLE);
    }

    /* 2. Configure timer timebase first (still stopped, 0% compare) before switching pin to AF */
    TIM_EnableCtrlPwmOutputs(tim, DISABLE);
    TIM_Enable(tim, DISABLE);

    TIM_InitTimBaseStruct(&tb_init);
    tb_init.Prescaler = psc;
    tb_init.CntMode   = TIM_CNT_MODE_UP;
    tb_init.Period    = arr;
    tb_init.ClkDiv    = 0U;
    tb_init.RepetCnt  = 0U;
    TIM_InitTimeBase(tim, &tb_init);

    /* 3. PWM Mode 1, active-HIGH, idle-LOW (0 = MOSFET OFF, ARR + 1 = MOSFET 100% ON) */
    TIM_InitOcStruct(&oc_init);
    oc_init.OcMode       = TIM_OCMODE_PWM1;
    oc_init.OutputState  = TIM_OUTPUT_STATE_ENABLE;
    oc_init.OutputNState = TIM_OUTPUT_NSTATE_DISABLE;
    oc_init.Pulse        = 0U;
    oc_init.OcPolarity   = TIM_OC_POLARITY_HIGH;
    oc_init.OcIdleState  = TIM_OC_IDLE_STATE_RESET;

    if (idx == 0U)
    {
        TIM_InitOc1(TIM8, &oc_init);
        TIM_ConfigOc1Preload(TIM8, TIM_OC_PRE_LOAD_ENABLE);
    }
    else
    {
        TIM_InitOc3(TIM1, &oc_init);
        TIM_ConfigOc3Preload(TIM1, TIM_OC_PRE_LOAD_ENABLE);
    }

    TIM_ConfigArPreload(tim, ENABLE);
    TIM_ConfigPrescaler(tim, psc, TIM_PSC_RELOAD_MODE_IMMEDIATE);

    /* 4. Route pin to hardware PWM alternate function */
    GPIO_InitStruct(&gpio_init);
    gpio_init.GPIO_Mode    = GPIO_MODE_AF_PP;
    gpio_init.GPIO_Speed   = GPIO_SPEED_HIGH;
    gpio_init.GPIO_Current = GPIO_DC_HIGH;
    gpio_init.GPIO_Pull    = GPIO_NO_PULL;

    if (idx == 0U)
    {
        gpio_init.Pin            = GPIO_PIN_5;
        gpio_init.GPIO_Alternate = GPIO_AF3_TIM8;
        GPIO_InitPeripheral(GPIOA, &gpio_init);
    }
    else
    {
        gpio_init.Pin            = GPIO_PIN_8;
        gpio_init.GPIO_Alternate = GPIO_AF5_TIM1;
        GPIO_InitPeripheral(GPIOB, &gpio_init);
    }

    /* 5. Start counter with MOEN enabled at 0% duty (output held LOW) */
    TIM_Enable(tim, ENABLE);
    TIM_EnableCtrlPwmOutputs(tim, ENABLE);

    s_ch[idx].freq_hz     = freq_hz;
    s_ch[idx].period      = arr;
    s_ch[idx].duty_pct    = 0U;
    s_ch[idx].initialized = true;
}

static bool mosfet_apply_single(uint8_t idx, uint32_t freq_hz, uint8_t duty_pct)
{
    TIM_Module *tim = (idx == 0U) ? TIM8 : TIM1;

    if (!s_ch[idx].initialized)
    {
        uint32_t init_freq = (freq_hz != 0UL) ? freq_hz : MOSFET_PWM_DEFAULT_HZ;
        if (init_freq < MOSFET_PWM_MIN_HZ || init_freq > MOSFET_PWM_MAX_HZ)
        {
            return false;
        }
        mosfet_init_single(idx, init_freq);
    }

    if (duty_pct > 100U)
    {
        duty_pct = 100U;
    }

    /* Update frequency only when requested and changed (avoids glitching smooth fades) */
    if (freq_hz != 0UL)
    {
        if (freq_hz < MOSFET_PWM_MIN_HZ || freq_hz > MOSFET_PWM_MAX_HZ)
        {
            return false;
        }

        if (freq_hz != s_ch[idx].freq_hz)
        {
            uint16_t psc, arr;
            mosfet_calc_timings(freq_hz, &psc, &arr);

            uint16_t ccr = mosfet_duty_to_ccr(duty_pct, arr);

            tim->AR = arr;
            if (idx == 0U) TIM_SetCmp1(TIM8, ccr);
            else           TIM_SetCmp3(TIM1, ccr);

            TIM_ConfigPrescaler(tim, psc, TIM_PSC_RELOAD_MODE_IMMEDIATE);

            s_ch[idx].freq_hz  = freq_hz;
            s_ch[idx].period   = arr;
            s_ch[idx].duty_pct = duty_pct;
            TIM_EnableCtrlPwmOutputs(tim, (duty_pct > 0U) ? ENABLE : DISABLE);
            return true;
        }
    }

    /* Duty-only update: glitch-free preload write */
    uint16_t ccr = mosfet_duty_to_ccr(duty_pct, s_ch[idx].period);
    if (idx == 0U) TIM_SetCmp1(TIM8, ccr);
    else           TIM_SetCmp3(TIM1, ccr);

    s_ch[idx].duty_pct = duty_pct;
    TIM_EnableCtrlPwmOutputs(tim, (duty_pct > 0U) ? ENABLE : DISABLE);
    return true;
}

void MosfetPWM_Init(void)
{
    mosfet_init_single(0U, MOSFET_PWM_DEFAULT_HZ);
    mosfet_init_single(1U, MOSFET_PWM_DEFAULT_HZ);
    MosfetPWM_AllOff();
}

bool MosfetPWM_Set(uint8_t ch, uint32_t freq_hz, uint8_t duty_pct)
{
    if (ch == MOSFET_CH_1)
    {
        return mosfet_apply_single(0U, freq_hz, duty_pct);
    }
    if (ch == MOSFET_CH_2)
    {
        return mosfet_apply_single(1U, freq_hz, duty_pct);
    }
    if (ch == MOSFET_CH_ALL)
    {
        bool ok1 = mosfet_apply_single(0U, freq_hz, duty_pct);
        bool ok2 = mosfet_apply_single(1U, freq_hz, duty_pct);
        return ok1 && ok2;
    }
    return false;
}

bool MosfetPWM_SetDuty(uint8_t ch, uint8_t duty_pct)
{
    return MosfetPWM_Set(ch, 0UL, duty_pct);
}

void MosfetPWM_AllOff(void)
{
    if (s_ch[0].initialized)
    {
        TIM_SetCmp1(TIM8, 0U);
        TIM_EnableCtrlPwmOutputs(TIM8, DISABLE);
        s_ch[0].duty_pct = 0U;
    }
    if (s_ch[1].initialized)
    {
        TIM_SetCmp3(TIM1, 0U);
        TIM_EnableCtrlPwmOutputs(TIM1, DISABLE);
        s_ch[1].duty_pct = 0U;
    }
}

uint32_t MosfetPWM_GetFrequency(uint8_t ch)
{
    if (ch == MOSFET_CH_1) return s_ch[0].freq_hz;
    if (ch == MOSFET_CH_2) return s_ch[1].freq_hz;
    return 0UL;
}

uint8_t MosfetPWM_GetDuty(uint8_t ch)
{
    if (ch == MOSFET_CH_1) return s_ch[0].duty_pct;
    if (ch == MOSFET_CH_2) return s_ch[1].duty_pct;
    return 0U;
}

bool MosfetPWM_IsActive(uint8_t ch)
{
    if (ch == MOSFET_CH_1) return (s_ch[0].initialized && s_ch[0].duty_pct > 0U);
    if (ch == MOSFET_CH_2) return (s_ch[1].initialized && s_ch[1].duty_pct > 0U);
    return (s_ch[0].duty_pct > 0U) || (s_ch[1].duty_pct > 0U);
}

/**
 * @brief Strong override of serial_rpc.c's weak `!PWM ch freq duty` hook
 */
bool SerialRPC_OnPwmCommand(uint8_t ch, uint32_t freq_hz, uint8_t duty_pct)
{
    return MosfetPWM_Set(ch, freq_hz, duty_pct);
}
