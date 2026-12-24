/**
 * @file button.c
 * @brief Debounced button timing and hold/multi-click detection using TIM6 + EXTI7
 *
 * Uses TIM6 (16-bit basic timer, polled with NO interrupt enabled) so:
 *  - TIM1 (PB8) and TIM8 (PA5) remain completely free for MOSFET PWM
 *  - LPTIM_TIM6_IRQHandler remains 100% dedicated to LPTIM STOP-mode wakeups
 */

#include "button.h"
#include "n32g031.h"
#include "n32g031_tim.h"
#include "n32g031_rcc.h"
#include "n32g031_gpio.h"
#include "n32g031_exti.h"

/* Button GPIO configuration (PA7, active LOW with pull-up) */
#define BUTTON_PORT         GPIOA
#define BUTTON_PIN          GPIO_PIN_7
#define BUTTON_EXTI_LINE    EXTI_LINE7

/* TIM6 configuration for 1ms hardware timebase (APB1 basic timer) */
#define BUTTON_TIMER        TIM6
#define BUTTON_TIMER_CLK    RCC_APB1_PERIPH_TIM6
#define BUTTON_SYSCLK_HZ    48000000UL

/* Direct EVTGEN (+0x14) & RCC_CFG (+0x04) to immediately latch prescaler and derive APB1 clock */
#define BUTTON_TIM_EVTGEN   (*(volatile uint16_t *)((uintptr_t)BUTTON_TIMER + 0x14UL))
#define BUTTON_RCC_CFG      (*(volatile uint32_t *)((uintptr_t)RCC + 0x04UL))

/* Shared state between EXTI7 ISR and main loop */
static volatile ButtonHandler_t g_button_handler = {0};
static volatile uint32_t s_ms_ticks = 0;
static volatile uint16_t s_last_tim_cnt = 0;

/* Critical section helpers (CMSIS Cortex-M0 PRIMASK save/restore) */
static uint32_t button_irq_lock(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    return primask;
}

static void button_irq_unlock(uint32_t primask)
{
    __set_PRIMASK(primask);
}

/* Read live active-LOW button state from PA7 */
static bool button_read_pin_low(void)
{
    return (GPIO_ReadInputDataBit(BUTTON_PORT, BUTTON_PIN) == RESET);
}

/**
 * @brief Derive actual TIM6 clock from 48 MHz HCLK and RCC_CFG APB1 prescaler
 * On N32G031: PPRE1 == /1 -> TIM6CLK = PCLK1; PPRE1 >= /2 -> TIM6CLK = 2 * PCLK1.
 */
static uint32_t button_get_tim6_clk_hz(void)
{
    uint32_t ppre1 = (BUTTON_RCC_CFG >> 8) & 0x07UL;

    switch (ppre1)
    {
        case 0x05UL: return BUTTON_SYSCLK_HZ / 2UL;  /* PCLK1 = HCLK/4  -> TIM6 = 24 MHz */
        case 0x06UL: return BUTTON_SYSCLK_HZ / 4UL;  /* PCLK1 = HCLK/8  -> TIM6 = 12 MHz */
        case 0x07UL: return BUTTON_SYSCLK_HZ / 8UL;  /* PCLK1 = HCLK/16 -> TIM6 = 6 MHz  */
        default:     return BUTTON_SYSCLK_HZ;        /* PCLK1 = HCLK/1 or /2 -> 48 MHz   */
    }
}

/**
 * @brief Advance monotonic 32-bit ms counter from 16-bit TIM6 CNT
 * Must be called with IRQs locked.
 */
static uint32_t button_sync_ticks_locked(void)
{
    uint16_t now_cnt = (uint16_t)TIM_GetCnt(BUTTON_TIMER);
    uint16_t delta   = (uint16_t)(now_cnt - s_last_tim_cnt);
    s_last_tim_cnt   = now_cnt;
    s_ms_ticks      += (uint32_t)delta;
    return s_ms_ticks;
}

static void button_begin_press_locked(uint32_t now)
{
    g_button_handler.raw_pressed          = true;
    g_button_handler.is_pressed           = false;
    g_button_handler.release_pending      = false;
    g_button_handler.press_start_time     = now;
    g_button_handler.long_triggered       = false;
    g_button_handler.very_long_triggered  = false;
    g_button_handler.pressed_on_wakeup    = false;
    g_button_handler.ignore_until_release = false;
}

static void button_finalize_release_locked(uint32_t release_ts)
{
    uint32_t duration = release_ts - g_button_handler.press_start_time;

    g_button_handler.raw_pressed     = false;
    g_button_handler.is_pressed      = false;
    g_button_handler.release_pending = false;

    if (g_button_handler.ignore_until_release)
    {
        g_button_handler.ignore_until_release = false;
        g_button_handler.press_duration       = duration;
        g_button_handler.long_triggered       = false;
        g_button_handler.very_long_triggered  = false;
        return;
    }

    if (duration < BUTTON_DEBOUNCE_MS)
    {
        return;
    }

    g_button_handler.press_duration = duration;

    if (!g_button_handler.long_triggered && !g_button_handler.very_long_triggered)
    {
        if (duration < BUTTON_SHORT_PRESS_MS)
        {
            g_button_handler.last_action = BUTTON_STATE_SHORT_PRESS;

            if (g_button_handler.click_count < 0xFFU)
            {
                g_button_handler.click_count++;
            }
            g_button_handler.last_click_time = release_ts;

            if (g_button_handler.click_count >= BUTTON_MULTICLICK_MAX)
            {
                g_button_handler.completed_clicks = g_button_handler.click_count;
                g_button_handler.click_count      = 0U;
            }
        }
        else
        {
            g_button_handler.last_action = BUTTON_STATE_LONG_PRESS;
            g_button_handler.click_count = 0U;
        }
    }

    g_button_handler.long_triggered      = false;
    g_button_handler.very_long_triggered = false;
}

/**
 * @brief Initialize TIM6 (1kHz / 1ms polled counter, no IRQ) and reset button state
 */
void Button_Init(void)
{
    TIM_TimeBaseInitType TIM_TimeBaseStructure;
    uint32_t primask  = button_irq_lock();
    uint32_t tim6_clk = button_get_tim6_clk_hz();

    RCC_EnableAPB1PeriphClk(BUTTON_TIMER_CLK, ENABLE);
    TIM_Enable(BUTTON_TIMER, DISABLE);

    TIM_InitTimBaseStruct(&TIM_TimeBaseStructure);
    TIM_TimeBaseStructure.Period    = 0xFFFFU;
    TIM_TimeBaseStructure.Prescaler = (uint16_t)((tim6_clk / 1000UL) - 1UL);
    TIM_TimeBaseStructure.ClkDiv    = 0U;
    TIM_TimeBaseStructure.CntMode   = TIM_CNT_MODE_UP;
    TIM_InitTimeBase(BUTTON_TIMER, &TIM_TimeBaseStructure);

    /* Ensure TIM6 update interrupt stays disabled (shared NVIC line with LPTIM) */
    TIM_ConfigInt(BUTTON_TIMER, TIM_INT_UPDATE, DISABLE);

    /* Latch prescaler immediately and clear update flag before enabling */
    BUTTON_TIM_EVTGEN = 0x0001U;
    TIM_ClrIntPendingBit(BUTTON_TIMER, TIM_INT_UPDATE);
    TIM_Enable(BUTTON_TIMER, ENABLE);

    s_last_tim_cnt = (uint16_t)TIM_GetCnt(BUTTON_TIMER);
    s_ms_ticks     = 0U;

    g_button_handler.press_start_time     = 0U;
    g_button_handler.press_duration       = 0U;
    g_button_handler.release_start_time   = 0U;
    g_button_handler.last_click_time      = 0U;
    g_button_handler.last_action          = BUTTON_STATE_NONE;
    g_button_handler.click_count          = 0U;
    g_button_handler.completed_clicks     = 0U;
    g_button_handler.is_pressed           = false;
    g_button_handler.raw_pressed          = false;
    g_button_handler.release_pending      = false;
    g_button_handler.long_triggered       = false;
    g_button_handler.very_long_triggered  = false;
    g_button_handler.pressed_on_wakeup    = false;
    g_button_handler.ignore_until_release = false;

    if (button_read_pin_low())
    {
        g_button_handler.raw_pressed          = true;
        g_button_handler.is_pressed           = true;
        g_button_handler.press_start_time     = 0U;
        g_button_handler.ignore_until_release = true;
    }

    button_irq_unlock(primask);
}

uint32_t Button_GetTicks(void)
{
    uint32_t primask = button_irq_lock();
    uint32_t now     = button_sync_ticks_locked();
    button_irq_unlock(primask);
    return now;
}

void Button_Update(void)
{
    uint32_t primask = button_irq_lock();
    uint32_t now     = button_sync_ticks_locked();
    bool pin_low     = button_read_pin_low();

    if (pin_low)
    {
        if (!g_button_handler.raw_pressed)
        {
            button_begin_press_locked(now);
        }
        else if (g_button_handler.release_pending)
        {
            g_button_handler.release_pending = false;
        }

        uint32_t held_ms = now - g_button_handler.press_start_time;

        if (!g_button_handler.is_pressed && (held_ms >= BUTTON_DEBOUNCE_MS))
        {
            g_button_handler.is_pressed = true;
        }

        if (g_button_handler.is_pressed && !g_button_handler.ignore_until_release)
        {
            if (!g_button_handler.very_long_triggered && (held_ms >= BUTTON_VERY_LONG_PRESS_MS))
            {
                g_button_handler.very_long_triggered = true;
                g_button_handler.long_triggered      = true;
                g_button_handler.click_count         = 0U;
                g_button_handler.last_action         = BUTTON_STATE_VERY_LONG_PRESS;
            }
            else if (!g_button_handler.long_triggered && (held_ms >= BUTTON_LONG_PRESS_MS))
            {
                g_button_handler.long_triggered = true;
                g_button_handler.click_count    = 0U;
                g_button_handler.last_action    = BUTTON_STATE_LONG_PRESS;
            }
        }
    }
    else
    {
        if (g_button_handler.raw_pressed)
        {
            if (!g_button_handler.release_pending)
            {
                g_button_handler.release_pending    = true;
                g_button_handler.release_start_time = now;
            }

            if ((now - g_button_handler.release_start_time) >= BUTTON_DEBOUNCE_MS)
            {
                button_finalize_release_locked(g_button_handler.release_start_time);
            }
        }

        if ((g_button_handler.click_count > 0U) &&
            !g_button_handler.raw_pressed &&
            ((now - g_button_handler.last_click_time) >= BUTTON_MULTICLICK_WINDOW_MS))
        {
            g_button_handler.completed_clicks = g_button_handler.click_count;
            g_button_handler.click_count      = 0U;
        }
    }

    button_irq_unlock(primask);
}

ButtonState_t Button_GetLastAction(void)
{
    return g_button_handler.last_action;
}

void Button_ClearAction(void)
{
    uint32_t primask = button_irq_lock();
    g_button_handler.last_action = BUTTON_STATE_NONE;
    button_irq_unlock(primask);
}

uint32_t Button_GetPressDuration(void)
{
    uint32_t primask = button_irq_lock();
    uint32_t duration;

    if (g_button_handler.is_pressed)
    {
        uint32_t now = button_sync_ticks_locked();
        duration = now - g_button_handler.press_start_time;
    }
    else
    {
        duration = g_button_handler.press_duration;
    }

    button_irq_unlock(primask);
    return duration;
}

bool Button_IsPressed(void)
{
    return g_button_handler.is_pressed || button_read_pin_low();
}

bool Button_WasPressedOnWakeup(void)
{
    return g_button_handler.pressed_on_wakeup;
}

void Button_SetPressedOnWakeup(void)
{
    uint32_t primask = button_irq_lock();
    uint32_t now     = button_sync_ticks_locked();

    g_button_handler.pressed_on_wakeup    = true;
    g_button_handler.ignore_until_release = true;

    if (!g_button_handler.raw_pressed)
    {
        g_button_handler.raw_pressed      = true;
        g_button_handler.is_pressed       = true;
        g_button_handler.release_pending  = false;
        g_button_handler.press_start_time = now;
    }

    button_irq_unlock(primask);
}

void Button_ClearPressedOnWakeup(void)
{
    uint32_t primask = button_irq_lock();
    g_button_handler.pressed_on_wakeup = false;
    button_irq_unlock(primask);
}

uint8_t Button_GetMultiClickCount(void)
{
    return g_button_handler.completed_clicks;
}

void Button_ClearMultiClickCount(void)
{
    uint32_t primask = button_irq_lock();
    g_button_handler.completed_clicks = 0U;
    button_irq_unlock(primask);
}

void Button_HandlePressInterrupt(void)
{
    uint32_t primask = button_irq_lock();
    uint32_t now     = button_sync_ticks_locked();

    if (!g_button_handler.raw_pressed)
    {
        button_begin_press_locked(now);
    }
    else if (g_button_handler.release_pending)
    {
        if ((now - g_button_handler.release_start_time) < BUTTON_DEBOUNCE_MS)
        {
            g_button_handler.release_pending = false;
        }
        else
        {
            button_finalize_release_locked(g_button_handler.release_start_time);
            button_begin_press_locked(now);
        }
    }

    button_irq_unlock(primask);
}

void Button_HandleReleaseInterrupt(void)
{
    uint32_t primask = button_irq_lock();
    uint32_t now     = button_sync_ticks_locked();

    if (g_button_handler.raw_pressed && !g_button_handler.release_pending)
    {
        g_button_handler.release_pending    = true;
        g_button_handler.release_start_time = now;
    }

    button_irq_unlock(primask);
}
