/**
 * @file sleep_wake.c
 * @brief Ultra-low-power zero-backfeed STOP mode, conditional LPTIM IWDG keep-alive,
 *        USART1 suspend/resume, and SWD presence detection for N32G031K8 (XD0011)
 *
 * Key power optimizations:
 *  - Suspends USART1 + DMA_CH1/CH2 before probing PA13/PA14 so battery units enter true STOP
 *  - Drives all SPI1/SPI2/LCD/analog/MOSFET pins LOW *before* cutting PB4 rail & PA12 (Q5)
 *  - Gates off TIM1/3/6/8, DMA, ADC, SPI1/2, and USART1 clocks before STOP
 *  - Sets PA13/PA14 to INPUT + NO_PULL in STOP (eliminates ~65-100 uA bleed into 5.1k CC1/CC2)
 *  - Only enables LSI + LPTIM when IWDG is active, and feeds IWDG at 8 MHz HSI without
 *    relocking the 48 MHz PLL
 */

#include "sleep_wake.h"
#include "iwdg.h"
#include "pwm.h"
#include "mosfet_pwm.h"
#include "serial_rpc.h"
#include "dma.h"
#include "nv3029.h"
#include "button.h"
#include "voltage_monitor.h"
#include "spi_flash.h"
#include "n32g031.h"
#include "n32g031_rcc.h"
#include "n32g031_gpio.h"
#include "n32g031_exti.h"
#include "n32g031_pwr.h"
#include "n32g031_lptim.h"
#include "n32g031_spi.h"
#include "n32g031_adc.h"
#include "n32g031_tim.h"
#include "core_cm0.h"

/* Default LPTIM periodic wake interval during STOP mode (seconds).
 * Only used when IWDG is enabled; keep at ~half your IWDG timeout (e.g. 10s for 20s IWDG). */
#define SLEEPWAKE_DEFAULT_LPTIM_SEC 10U

/* Board GPIO definitions */
#define SW_BUTTON_PORT      GPIOA
#define SW_BUTTON_PIN       GPIO_PIN_7
#define SW_BUTTON_EXTI      EXTI_LINE7

#define SW_MIC_PORT         GPIOA
#define SW_MIC_PIN          GPIO_PIN_3
#define SW_MIC_EXTI         EXTI_LINE3

#define SW_SWDIO_PIN        GPIO_PIN_13
#define SW_SWCLK_PIN        GPIO_PIN_14
#define SW_SWCLK_EXTI       EXTI_LINE14  /* PA14 */
#define SW_LPTIM_EXTI       EXTI_LINE23  /* LPTIM wake */

#define SW_BATT_DIV_PORT    GPIOA
#define SW_BATT_DIV_PIN     GPIO_PIN_12  /* Q5 (H311) high-side switch for PB2 battery divider */
#define SW_CHRG_PORT        GPIOB
#define SW_CHRG_PIN         GPIO_PIN_1
#define SW_CHRG_EXTI        EXTI_LINE1  /* PB1 (active-LOW charger plug-in) */
#define SW_ISET_PORT        GPIOB
#define SW_ISET_PIN         GPIO_PIN_0
#define SW_BL_PORT          GPIOA
#define SW_BL_PIN           GPIO_PIN_6

#if defined(RCC_AHB_PERIPH_ADC)
  #define SW_ADC_AHB_CLK    RCC_AHB_PERIPH_ADC
#else
  #define SW_ADC_AHB_CLK    RCC_AHBPCLKEN_ADCEN
#endif

/* Cortex-M0 DHCSR (CoreDebug is optional in some CMSIS-M0 headers) */
#if defined(CoreDebug)
  #define SW_DHCSR_VAL      (CoreDebug->DHCSR)
  #define SW_DHCSR_DEBUGEN  CoreDebug_DHCSR_C_DEBUGEN_Msk
#else
  #define SW_DHCSR_VAL      (*(volatile uint32_t *)0xE000EDF0UL)
  #define SW_DHCSR_DEBUGEN  (0x00000001UL)
#endif

/* N32G031 DBG_CTRL register (located at PWR + 0x30 in N32G031 SVD) */
#if defined(DBG)
  #define SW_DBG_CTRL       (DBG->CTRL)
#else
  #define SW_DBG_CTRL       (*(volatile uint32_t *)((uintptr_t)PWR + 0x30UL))
#endif

/* Sleep/Wake state machine */
static volatile bool g_is_sleeping              = false;
static volatile bool g_is_ultra_low_power       = false;
static volatile bool g_wake_interrupt_triggered = false;
static volatile bool g_lptim_wake_triggered     = false;
static volatile bool g_swd_wake_triggered       = false;
static volatile bool g_lptim_initialized        = false;

static uint32_t g_timeout_sec         = 0U;
static uint32_t g_last_activity_ms    = 0U;
static uint32_t g_lptim_wake_interval = SLEEPWAKE_DEFAULT_LPTIM_SEC;
static bool     g_debug_mode          = false;

/* Saved backlight brightness (MOSFET PWM outputs always wake safely at 0% OFF) */
static uint8_t g_saved_backlight_brightness = 50U;

/**
 * @brief Feed IWDG if it has been enabled
 */
static void sleep_feed_watchdog(void)
{
    if (IWDG_IsEnabled())
    {
        IWDG_Feed();
    }
}

/**
 * @brief Restore 48 MHz PLL system clock after waking from STOP mode (HSI 8 MHz default)
 */
static void SleepWake_RestoreSystemClock(void)
{
    extern void SystemInit(void);
    SystemInit();
    for (volatile uint32_t i = 0; i < 10000U; i++) {}
}

/**
 * @brief Configure PA13 (SWDIO, pull-up) and PA14 (SWCLK, pull-down) in AF0 SWD mode
 */
static void sleep_config_swd_pins_af0(void)
{
    GPIO_InitType gpio_init;

    GPIO_InitStruct(&gpio_init);
    gpio_init.GPIO_Mode      = GPIO_MODE_AF_PP;
    gpio_init.GPIO_Alternate = 0U; /* AF0 = SWD */
    gpio_init.Pin            = SW_SWDIO_PIN;
    gpio_init.GPIO_Pull      = GPIO_PULL_UP;
    GPIO_InitPeripheral(GPIOA, &gpio_init);

    gpio_init.Pin            = SW_SWCLK_PIN;
    gpio_init.GPIO_Pull      = GPIO_PULL_DOWN;
    GPIO_InitPeripheral(GPIOA, &gpio_init);
}

/**
 * @brief Enable or disable EXTI14 rising-edge wake on PA14 (SWCLK)
 * Enabled ONLY while entering STOP mode; disabled immediately on wake so active
 * SWD clocking never triggers EXTI4_15_IRQHandler.
 */
static void sleep_set_swclk_wake(bool enable)
{
#if SLEEPWAKE_ALLOW_SWCLK_WAKE
    EXTI_InitType exti_init;

    if (enable)
    {
        RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_AFIO, ENABLE);
        GPIO_ConfigEXTILine(GPIOA_PORT_SOURCE, GPIO_PIN_SOURCE14);
        EXTI_ClrITPendBit(SW_SWCLK_EXTI);
    }

    EXTI_InitStruct(&exti_init);
    exti_init.EXTI_Line    = SW_SWCLK_EXTI;
    exti_init.EXTI_Mode    = EXTI_Mode_Interrupt;
    exti_init.EXTI_Trigger = EXTI_Trigger_Rising_Falling;
    exti_init.EXTI_LineCmd = enable ? ENABLE : DISABLE;
    EXTI_InitPeripheral(&exti_init);

    if (!enable)
    {
        EXTI_ClrITPendBit(SW_SWCLK_EXTI);
    }
#else
    (void)enable;
#endif
}

/**
 * @brief Zero-backfeed shutdown of LCD, Flash, USART1, timers, SPI1/2, ADC, and board GPIOs
 *
 * Drives all SPI/LCD/analog/spare pins LOW *before* cutting PB4 (LCD+Flash rail) and
 * PA12 (Q5 battery divider switch) so zero current backfeeds through IC ESD clamp diodes.
 * Leaves PA13/PA14 as INPUT + NO_PULL to avoid bleeding ~65-100 uA through onboard 5.1k CC resistors.
 */
static void sleep_power_down_board(void)
{
    GPIO_InitType gpio_init;

    sleep_feed_watchdog();

    /* 1. Put LCD controller to sleep cleanly before cutting power */
    LCD_cs_low();
    LCD_SendCommand_DMA(LCD_CMD_DISPOFF); /* 0x28 */
    Delay(10);
    LCD_SendCommand_DMA(LCD_CMD_SLPIN);   /* 0x10 */
    Delay(10);
    LCD_cs_high();

    /* 2. Save user-restorable backlight level */
    g_saved_backlight_brightness = PWM_GetDutyCycle();

    /* 3. Suspend USART1/DMA, shut down backlight & MOSFET PWMs, and gate timer/DMA clocks */
    SerialRPC_Suspend();
    PWM_SetDutyCycle(0);
    MosfetPWM_AllOff();

    TIM_Enable(TIM1, DISABLE);
    TIM_Enable(TIM3, DISABLE);
    TIM_Enable(TIM6, DISABLE);
    TIM_Enable(TIM8, DISABLE);
    RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_TIM3 | RCC_APB1_PERIPH_TIM6, DISABLE);
    RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_TIM1 | RCC_APB2_PERIPH_TIM8, DISABLE);
    RCC_EnableAHBPeriphClk(RCC_AHB_PERIPH_DMA, DISABLE);

    /* 4. Shut down ADC, VREFINT, Temp Sensor, and ADC clock (saves ~1-2 mA) */
    ADC_EnableTempSensor(DISABLE);
    ADC_EnableVrefint(DISABLE);
    ADC_Enable(ADC, DISABLE);
    ADC_DeInit(ADC);
    RCC_EnableAHBPeriphClk(SW_ADC_AHB_CLK, DISABLE);

    /* 5. Disable SPI1 (LCD) and SPI2 (Flash) peripherals & clocks */
    SPI_Enable(NV3029_SPI, DISABLE);
    SPI_I2S_DeInit(NV3029_SPI);
    RCC_EnableAPB2PeriphClk(NV3029_SPI_CLK, DISABLE);

    SPI_Enable(sFLASH_SPI, DISABLE);
    SPI_I2S_DeInit(sFLASH_SPI);
    RCC_EnableAPB2PeriphClk(sFLASH_SPI_CLK, DISABLE);

    /* 6. Drive ALL SPI1/SPI2/LCD/analog/MOSFET/spare pins LOW FIRST (zero backfeed transient) */
    GPIO_InitStruct(&gpio_init);
    gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_PP;
    gpio_init.GPIO_Pull = GPIO_NO_PULL;

    /* PA0, PA1, PA2, PA4, PA5, PA8, PA9, PA10, PA11, PA15 -> LOW */
    gpio_init.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_4 | GPIO_PIN_5 |
                    GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_11 | GPIO_PIN_15;
    GPIO_InitPeripheral(GPIOA, &gpio_init);
    GPIO_ResetBits(GPIOA, gpio_init.Pin);

    /* PB0 (ISET keep LOW for charging), PB2, PB3, PB5, PB6, PB7, PB8 -> LOW */
    gpio_init.Pin = GPIO_PIN_0 | GPIO_PIN_2 | GPIO_PIN_3 | GPIO_PIN_5 |
                    GPIO_PIN_6 | GPIO_PIN_7 | GPIO_PIN_8;
    GPIO_InitPeripheral(GPIOB, &gpio_init);
    GPIO_ResetBits(GPIOB, gpio_init.Pin);

    /* PA6 (LCD Backlight) -> Open-Drain HIGH (active-LOW off, zero leakage) */
    gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_OD;
    gpio_init.GPIO_Pull = GPIO_NO_PULL;
    gpio_init.Pin       = SW_BL_PIN;
    GPIO_InitPeripheral(SW_BL_PORT, &gpio_init);
    GPIO_SetBits(SW_BL_PORT, SW_BL_PIN);

    /* PC14, PC15 -> LOW to prevent floating input leakage */
    gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_PP;
    gpio_init.GPIO_Pull = GPIO_NO_PULL;
    gpio_init.Pin       = GPIO_PIN_14 | GPIO_PIN_15;
    GPIO_InitPeripheral(GPIOC, &gpio_init);
    GPIO_ResetBits(GPIOC, GPIO_PIN_14 | GPIO_PIN_15);

    /* 7. THEN cut LCD+Flash rail (PB4 HIGH/Hi-Z) and Q5 battery divider switch (PA12 LOW) */
    gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_OD;
    gpio_init.GPIO_Pull = GPIO_NO_PULL;
    gpio_init.Pin       = GPIO_PIN_4;
    GPIO_InitPeripheral(GPIOB, &gpio_init);
    GPIO_SetBits(LCD_FLASH_PWR_EN_PIN); /* PB4 Hi-Z -> rail OFF */

    gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_PP;
    gpio_init.GPIO_Pull = GPIO_NO_PULL;
    gpio_init.Pin       = SW_BATT_DIV_PIN;
    GPIO_InitPeripheral(SW_BATT_DIV_PORT, &gpio_init);
    GPIO_ResetBits(SW_BATT_DIV_PORT, SW_BATT_DIV_PIN); /* PA12 LOW -> Q5 OFF */

    /* 8. Configure wake inputs (PA7 PU, PA3 PD, PB1 PU) and PA13/PA14 NO_PULL
     *    (onboard 5.1k CC1/CC2 pulldowns hold PA13/PA14 cleanly at 0V when unplugged) */
    gpio_init.GPIO_Mode = GPIO_MODE_INPUT;
    gpio_init.Pin       = SW_BUTTON_PIN;
    gpio_init.GPIO_Pull = GPIO_PULL_UP;
    GPIO_InitPeripheral(SW_BUTTON_PORT, &gpio_init);

    gpio_init.Pin       = SW_MIC_PIN;
    gpio_init.GPIO_Pull = GPIO_PULL_DOWN;
    GPIO_InitPeripheral(SW_MIC_PORT, &gpio_init);

    gpio_init.Pin       = SW_CHRG_PIN;
    gpio_init.GPIO_Pull = GPIO_PULL_UP;
    GPIO_InitPeripheral(SW_CHRG_PORT, &gpio_init);

    gpio_init.Pin       = SW_SWDIO_PIN | SW_SWCLK_PIN;
    gpio_init.GPIO_Pull = GPIO_NO_PULL;
    GPIO_InitPeripheral(GPIOA, &gpio_init);
}

/**
 * @brief Initialize sleep/wake system
 */
void SleepWake_Init(uint32_t timeout_sec)
{
    g_timeout_sec                = timeout_sec;
    g_last_activity_ms           = Button_GetTicks();
    g_is_sleeping                = false;
    g_is_ultra_low_power         = false;
    g_wake_interrupt_triggered   = false;
    g_lptim_wake_triggered       = false;
    g_swd_wake_triggered         = false;
    g_saved_backlight_brightness = 50U;

    SleepWake_InitExternalInterrupts();

    /* Only spin up LSI + LPTIM if IWDG is active; saves idle power and prevents 10s wakes */
    if (IWDG_IsEnabled())
    {
        SleepWake_InitLPTIM(g_lptim_wake_interval);
    }
}

/**
 * @brief Configure EXTI3 (MIC, rising) and EXTI7 (BUTTON, rising+falling) via AFIO SDK calls
 */
void SleepWake_InitExternalInterrupts(void)
{
    EXTI_InitType exti_init;

    RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_AFIO, ENABLE);
    GPIO_ConfigEXTILine(GPIOA_PORT_SOURCE, GPIO_PIN_SOURCE3);
    GPIO_ConfigEXTILine(GPIOA_PORT_SOURCE, GPIO_PIN_SOURCE7);

    EXTI_ClrITPendBit(SW_BUTTON_EXTI | SW_MIC_EXTI);

    /* PA7 BUTTON: both edges so button.c tracks exact press and release durations */
    EXTI_InitStruct(&exti_init);
    exti_init.EXTI_Line    = SW_BUTTON_EXTI;
    exti_init.EXTI_Mode    = EXTI_Mode_Interrupt;
    exti_init.EXTI_Trigger = EXTI_Trigger_Rising_Falling;
    exti_init.EXTI_LineCmd = ENABLE;
    EXTI_InitPeripheral(&exti_init);

    /* PA3 MIC: rising edge (puff sensor active HIGH) */
    exti_init.EXTI_Line    = SW_MIC_EXTI;
    exti_init.EXTI_Trigger = EXTI_Trigger_Rising;
    exti_init.EXTI_LineCmd = ENABLE;
    EXTI_InitPeripheral(&exti_init);
    GPIO_ConfigEXTILine(GPIOB_PORT_SOURCE, GPIO_PIN_SOURCE1);
    EXTI_ClrITPendBit(SW_BUTTON_EXTI | SW_MIC_EXTI | SW_CHRG_EXTI);

    /* PB1 CHRG: falling edge wakes from STOP when USB-C charging starts */
    exti_init.EXTI_Line    = SW_CHRG_EXTI;
    exti_init.EXTI_Trigger = EXTI_Trigger_Falling;
    exti_init.EXTI_LineCmd = ENABLE;
    EXTI_InitPeripheral(&exti_init);

    NVIC_SetPriority(EXTI0_1_IRQn, 2);
    NVIC_EnableIRQ(EXTI0_1_IRQn);

    /* Keep SWCLK EXTI14 disabled during normal run mode */
    sleep_set_swclk_wake(false);

    NVIC_SetPriority(EXTI2_3_IRQn, 2);
    NVIC_SetPriority(EXTI4_15_IRQn, 2);
    NVIC_EnableIRQ(EXTI2_3_IRQn);
    NVIC_EnableIRQ(EXTI4_15_IRQn);
}

void SleepWake_DisableExternalInterrupts(void)
{
    EXTI_InitType exti_init;

    EXTI_InitStruct(&exti_init);
    exti_init.EXTI_Mode    = EXTI_Mode_Interrupt;
    exti_init.EXTI_LineCmd = DISABLE;

    exti_init.EXTI_Line    = SW_BUTTON_EXTI;
    exti_init.EXTI_Trigger = EXTI_Trigger_Rising_Falling;
    EXTI_InitPeripheral(&exti_init);

    exti_init.EXTI_Line    = SW_MIC_EXTI;
    exti_init.EXTI_Trigger = EXTI_Trigger_Rising;
    EXTI_InitPeripheral(&exti_init);

    exti_init.EXTI_Line    = SW_CHRG_EXTI;
    exti_init.EXTI_Trigger = EXTI_Trigger_Falling;
    EXTI_InitPeripheral(&exti_init);

    sleep_set_swclk_wake(false);

    NVIC_DisableIRQ(EXTI2_3_IRQn);
    NVIC_DisableIRQ(EXTI4_15_IRQn);
    NVIC_DisableIRQ(EXTI0_1_IRQn);

}

void SleepWake_EnableExternalInterrupts(void)
{
    SleepWake_InitExternalInterrupts();
}

bool SleepWake_IsWakeInterruptTriggered(void)
{
    return g_wake_interrupt_triggered;
}

void SleepWake_ClearWakeInterrupt(void)
{
    g_wake_interrupt_triggered = false;
    g_swd_wake_triggered       = false;
}

void SleepWake_EnableTimeout(uint32_t timeout_sec)
{
    g_timeout_sec      = timeout_sec;
    g_last_activity_ms = Button_GetTicks();
}

void SleepWake_DisableTimeout(void)
{
    g_timeout_sec      = 0U;
    g_last_activity_ms = Button_GetTicks();
}

void SleepWake_ResetTimer(void)
{
    if (!g_is_sleeping)
    {
        g_last_activity_ms = Button_GetTicks();
    }
}

bool SleepWake_CheckTimeout(void)
{
    if (g_timeout_sec == 0U || g_is_sleeping)
    {
        return false;
    }

    uint32_t elapsed_ms = Button_GetTicks() - g_last_activity_ms;
    return (elapsed_ms >= (g_timeout_sec * 1000UL));
}

uint32_t SleepWake_GetTimeRemaining(void)
{
    if (g_timeout_sec == 0U || g_is_sleeping)
    {
        return 0U;
    }

    uint32_t timeout_ms = g_timeout_sec * 1000UL;
    uint32_t elapsed_ms = Button_GetTicks() - g_last_activity_ms;
    if (elapsed_ms >= timeout_ms)
    {
        return 0U;
    }

    return (timeout_ms - elapsed_ms + 999UL) / 1000UL;
}

bool SleepWake_IsTimeoutEnabled(void)
{
    return (g_timeout_sec > 0U);
}

bool SleepWake_IsSleeping(void)
{
    return g_is_sleeping;
}

/**
 * @brief Light sleep (screen, backlight, and MOSFETs off; SWD/UART/RAM stay active)
 */
void SleepWake_GoToSleep(void)
{
    if (g_is_sleeping)
    {
        return;
    }

    g_saved_backlight_brightness = PWM_GetDutyCycle();

    PWM_SetDutyCycle(0);
    MosfetPWM_AllOff();

    LCD_cs_low();
    LCD_SendCommand_DMA(LCD_CMD_DISPOFF);
    LCD_cs_high();

    g_is_sleeping = true;
}

/**
 * @brief Wake from light sleep (or delegates to full restore if in ultra-low-power mode)
 */
void SleepWake_WakeUp(void)
{
    if (!g_is_sleeping)
    {
        return;
    }

    if (g_is_ultra_low_power)
    {
        SleepWake_RestoreFullPower();
        return;
    }

    LCD_cs_low();
    LCD_SendCommand_DMA(LCD_CMD_DISPON);
    LCD_cs_high();

    PWM_SetDutyCycle(g_saved_backlight_brightness);

    g_is_sleeping      = false;
    g_last_activity_ms = Button_GetTicks();
}

void EXTI0_1_IRQHandler(void)
{
    if (EXTI_GetITStatus(SW_CHRG_EXTI) != RESET)
    {
        g_wake_interrupt_triggered = true;
        EXTI_ClrITPendBit(SW_CHRG_EXTI);
    }
}




/**
 * @brief EXTI2_3 IRQ Handler (MIC_PIN on PA3 / EXTI3)
 */
void EXTI2_3_IRQHandler(void)
{
    if (EXTI_GetITStatus(SW_MIC_EXTI) != RESET)
    {
        g_wake_interrupt_triggered = true;
        EXTI_ClrITPendBit(SW_MIC_EXTI);
    }
}

/**
 * @brief EXTI4_15 IRQ Handler (BUTTON on PA7 / EXTI7 and SWCLK wake on PA14 / EXTI14)
 */
void EXTI4_15_IRQHandler(void)
{
    if (EXTI_GetITStatus(SW_BUTTON_EXTI) != RESET)
    {
        bool button_high = (GPIO_ReadInputDataBit(SW_BUTTON_PORT, SW_BUTTON_PIN) != RESET);
        if (!button_high)
        {
            Button_HandlePressInterrupt();
        }
        else
        {
            Button_HandleReleaseInterrupt();
        }

        g_wake_interrupt_triggered = true;
        EXTI_ClrITPendBit(SW_BUTTON_EXTI);
    }
#if SLEEPWAKE_ALLOW_SWCLK_WAKE
    if (EXTI_GetITStatus(SW_SWCLK_EXTI) != RESET)
    {
        g_swd_wake_triggered = true;
        /* Mask EXTI14 immediately so subsequent SWD clock edges never spam the ISR */
        EXTI->IMASK &= ~SW_SWCLK_EXTI;
        EXTI_ClrITPendBit(SW_SWCLK_EXTI);
    }
#endif

}

/**
 * @brief Initialize LPTIM + EXTI23 for periodic STOP-mode wakeup (1..60s)
 */
void SleepWake_InitLPTIM(uint32_t wake_interval_sec)
{
    LPTIM_InitType lptim_init;
    EXTI_InitType  exti_init;

    if (wake_interval_sec == 0U)
    {
        wake_interval_sec = SLEEPWAKE_DEFAULT_LPTIM_SEC;
    }
    if (wake_interval_sec > 60U)
    {
        wake_interval_sec = 60U;
    }
    g_lptim_wake_interval = wake_interval_sec;

    /* Enable LSI (~32-40 kHz) and wait until stable */
    RCC_EnableLsi(ENABLE);
    uint32_t timeout = 100000U;
    while ((RCC_GetFlagStatus(RCC_LSCTRL_FLAG_LSIRD) == RESET) && --timeout) {}

    /* Enable EXTI23 rising-edge interrupt (REQUIRED on N32G031 for LPTIM STOP wakeup) */
    EXTI_ClrITPendBit(SW_LPTIM_EXTI);
    EXTI_InitStruct(&exti_init);
    exti_init.EXTI_Line    = SW_LPTIM_EXTI;
    exti_init.EXTI_Mode    = EXTI_Mode_Interrupt;
    exti_init.EXTI_Trigger = EXTI_Trigger_Rising;
    exti_init.EXTI_LineCmd = ENABLE;
    EXTI_InitPeripheral(&exti_init);

    /* Clock LPTIM from LSI */
    RCC_ConfigLPTIMClk(RCC_LPTIMCLK_SRC_LSI);
    RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_LPTIM, ENABLE);

    LPTIM_DeInit(LPTIM);
    lptim_init.Prescaler   = LPTIM_PRESCALER_DIV32; /* ~1-1.25 kHz tick from LSI */
    lptim_init.ClockSource = LPTIM_CLK_SOURCE_INTERNAL;
    lptim_init.Waveform    = LPTIM_OUTPUT_WAVEFORM_PWM;
    lptim_init.Polarity    = LPTIM_OUTPUT_POLARITY_REGULAR;
    LPTIM_Init(LPTIM, &lptim_init);

    uint32_t arr_value = (wake_interval_sec * 1000UL) - 1UL;
    if (arr_value > 0xFFFFUL)
    {
        arr_value = 0xFFFFUL;
    }

    LPTIM_Enable(LPTIM);
    LPTIM_SetAutoReload(LPTIM, (uint16_t)arr_value);
    LPTIM_EnableIT_ARRM(LPTIM);

    NVIC_SetPriority(LPTIM_TIM6_IRQn, 1);
    NVIC_EnableIRQ(LPTIM_TIM6_IRQn);

    LPTIM_StartCounter(LPTIM, LPTIM_OPERATING_MODE_CONTINUOUS);
    g_lptim_initialized = true;
}

/**
 * @brief LPTIM / EXTI23 interrupt handler
 */
void LPTIM_TIM6_IRQHandler(void)
{
    if (LPTIM_IsActiveFlag_ARRM(LPTIM) != RESET)
    {
        g_lptim_wake_triggered = true;
        LPTIM_ClearFLAG_ARRM(LPTIM);
    }

    if (LPTIM_IsActiveFlag_CMPM(LPTIM) != RESET)
    {
        g_lptim_wake_triggered = true;
        LPTIM_ClearFLAG_CMPM(LPTIM);
    }

    EXTI_ClrITPendBit(SW_LPTIM_EXTI);
}

bool SleepWake_IsLPTIMWake(void)
{
    return g_lptim_wake_triggered;
}

bool SleepWake_IsSWDWake(void)
{
    return g_swd_wake_triggered;
}

/**
 * @brief Detect whether an active SWD debugger or powered host (driving PA13/PA14 HIGH) is attached
 */
bool SleepWake_IsSWDConnected(void)
{
    /* Layer 1: Active debug session attached (clears on battery power-cycle) */
    if ((SW_DHCSR_VAL & SW_DHCSR_DEBUGEN) != 0UL)
    {
        return true;
    }

    /* Do not perturb PA13/PA14 pulls while USART1 is actively transferring */
    if (SerialRPC_IsActive())
    {
        return false;
    }

    /* Layer 2: PA13 (SWDIO/CC1) & PA14 (SWCLK/CC2) have onboard 5.1k Rd pulldowns.
     * Release internal pulls briefly; unplugged reads LOW/LOW, powered host/bridge reads HIGH. */
    uint32_t primask    = __get_PRIMASK();
    __disable_irq();

    uint32_t saved_pupd = GPIOA->PUPD;
    GPIOA->PUPD = saved_pupd & ~(0xFUL << 26);
    for (volatile uint32_t i = 0; i < 400U; i++) {}

    bool swdio_high = (GPIO_ReadInputDataBit(GPIOA, SW_SWDIO_PIN) != RESET);
    bool swclk_high = (GPIO_ReadInputDataBit(GPIOA, SW_SWCLK_PIN) != RESET);

    GPIOA->PUPD = saved_pupd;
    __set_PRIMASK(primask);

    return (swdio_high || swclk_high);
}

/**
 * @brief Enter ultra-low-power STOP mode (or Rail-Off Light Sleep if debugger/host is attached)
 *
 * When IWDG is enabled, LPTIM wakes periodically inside an HSI-only STOP loop so the watchdog
 * is fed at 8 MHz without wasting power relocking the 48 MHz PLL.
 */
void SleepWake_EnterUltraLowPower(void)
{
    /* First entry: suspend USART1, power down LCD/Flash/ADC/SPI/PWM, and set zero-backfeed pins */
    if (!g_is_ultra_low_power)
    {
        sleep_power_down_board();
        g_is_ultra_low_power = true;
        g_is_sleeping        = true;
    }

    /* Lazily initialize LPTIM only if IWDG was enabled after SleepWake_Init() */
    if (IWDG_IsEnabled() && !g_lptim_initialized)
    {
        SleepWake_InitLPTIM(g_lptim_wake_interval);
    }

    /* Clear stale flags and pending interrupts before sleeping */
    g_wake_interrupt_triggered = false;
    g_lptim_wake_triggered     = false;
    g_swd_wake_triggered       = false;
    //EXTI_ClrITPendBit(SW_BUTTON_EXTI | SW_MIC_EXTI | SW_SWCLK_EXTI | SW_LPTIM_EXTI);
    EXTI_ClrITPendBit(SW_BUTTON_EXTI | SW_MIC_EXTI | SW_CHRG_EXTI | SW_SWCLK_EXTI | SW_LPTIM_EXTI);


    /* Probe physical PA13/PA14 (now that USART1 is suspended) and optional charger pin */
    bool block_deep_stop = SleepWake_IsSWDConnected();
#if SLEEPWAKE_PREVENT_STOP_ON_CHRG
    if (GPIO_ReadInputDataBit(SW_CHRG_PORT, SW_CHRG_PIN) == RESET)
    {
        block_deep_stop = true;
    }
#endif

    if (block_deep_stop)
    {
        /* ==================================================================
         * HEADLESS SWD-READY SLEEP (Programmer Attached, Screen/Rails OFF):
         * Set DBG_CTRL.SLEEP (bit 0) so HCLK/AHB-AP stays live for SWD during WFI.
         * ================================================================== */
        sleep_config_swd_pins_af0();
        sleep_set_swclk_wake(false);
        RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_PWR, ENABLE);
        SW_DBG_CTRL |= (1UL << 0);   /* DBG_CTRL.SLEEP = 1 (keep SWD live in WFI) */
        RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_PWR, DISABLE);

        sleep_feed_watchdog();
        SCB->SCR &= ~SCB_SCR_SLEEPDEEP_Msk;
        __DSB();
        __WFI();
        sleep_feed_watchdog();
        return;
    }

    /* TRUE ULTRA-LOW-POWER STOP MODE (Standalone Battery) */
    sleep_set_swclk_wake(true);
    RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_PWR, ENABLE);
    if (g_debug_mode) {
        SW_DBG_CTRL |= (1UL << 1) | (1UL << 0);
    } else {
        SW_DBG_CTRL &= ~0x03UL; /* Clear SLEEP & STOP debug bits for lowest uA */
    }

    while (1)
    {
        g_lptim_wake_triggered = false;
        EXTI_ClrITPendBit(SW_BUTTON_EXTI | SW_MIC_EXTI | SW_CHRG_EXTI | SW_SWCLK_EXTI | SW_LPTIM_EXTI);
        sleep_feed_watchdog();

        PWR_EnterSTOPMode(PWR_PDEntry_WFI);

        /* ===== EXECUTION RESUMES HERE ON 8 MHz HSI ===== */
        sleep_feed_watchdog();

        if (g_wake_interrupt_triggered || g_swd_wake_triggered ||
            ((SW_DHCSR_VAL & SW_DHCSR_DEBUGEN) != 0UL))
        {
            break;
        }
    }

    sleep_set_swclk_wake(false);
    SCB->SCR &= ~SCB_SCR_SLEEPDEEP_Msk;

    /* Restore 48 MHz PLL from 8 MHz HSI */
    SleepWake_RestoreSystemClock();

    /* Headless SWD wake from STOP: restore AF0 SWD + DBG_SLEEP, keep LCD/Flash OFF */
    if (g_swd_wake_triggered && !g_wake_interrupt_triggered)
    {
        g_swd_wake_triggered = false;
        sleep_config_swd_pins_af0();
        SW_DBG_CTRL |= (1UL << 0); /* Keep SWD/AHB-AP accessible during WFI */
        RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_PWR, DISABLE);
        sleep_feed_watchdog();
        __DSB();
        __WFI();
        sleep_feed_watchdog();
        return;
    }

    RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_PWR, DISABLE);


}

/**
 * @brief Handle wake from ultra-low power mode
 * @return true if restored to full run mode; false to loop back into sleep
 */
bool SleepWake_HandleUltraLowPowerWake(void)
{
    if (!g_is_ultra_low_power)
    {
        return true;
    }

    /* Only Button (PA7), Mic (PA3), or Charger (PB1) wakes the full display */
    if (g_wake_interrupt_triggered)
    {
        sleep_feed_watchdog();
        SleepWake_RestoreFullPower();
        g_wake_interrupt_triggered = false;
        g_lptim_wake_triggered     = false;
        g_swd_wake_triggered       = false;
        return true;
    }

    /* LPTIM or headless SWD wake: feed IWDG and loop back into SleepWake_EnterUltraLowPower() */
    g_lptim_wake_triggered = false;
    g_swd_wake_triggered   = false;
    sleep_feed_watchdog();
    return false;
}


/**
 * @brief Restore full active hardware without recursively resetting SleepWake settings
 */
void SleepWake_RestoreFullPower(void)
{
    if (!g_is_ultra_low_power)
    {
        return;
    }

    GPIO_InitType gpio_init;

    sleep_feed_watchdog();

    /* 1. Re-enable GPIO/AFIO/DMA clocks & restore SWD pins to AF0 */
    RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_GPIOA | RCC_APB2_PERIPH_GPIOB |
                            RCC_APB2_PERIPH_GPIOC | RCC_APB2_PERIPH_AFIO, ENABLE);
    RCC_EnableAHBPeriphClk(RCC_AHB_PERIPH_DMA, ENABLE);
    sleep_config_swd_pins_af0();

    /* 2. Restore power rails (PB4 LOW = LCD+Flash ON, PA12 HIGH = Q5 battery divider ON) */
    GPIO_InitStruct(&gpio_init);
    gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_OD;
    gpio_init.GPIO_Pull = GPIO_NO_PULL;
    gpio_init.Pin       = GPIO_PIN_4;
    GPIO_InitPeripheral(GPIOB, &gpio_init);
    GPIO_ResetBits(LCD_FLASH_PWR_EN_PIN); /* PB4 LOW -> rail ON */

    gpio_init.GPIO_Mode = GPIO_MODE_OUTPUT_PP;
    gpio_init.Pin       = SW_BATT_DIV_PIN;
    GPIO_InitPeripheral(SW_BATT_DIV_PORT, &gpio_init);
    GPIO_SetBits(SW_BATT_DIV_PORT, SW_BATT_DIV_PIN); /* PA12 HIGH -> Q5 ON */

    /* 3. Restore digital outputs (PA4 LOW, PB0 ISET LOW = charging enabled) and inputs */
    gpio_init.Pin = GPIO_PIN_4;
    GPIO_InitPeripheral(GPIOA, &gpio_init);
    GPIO_ResetBits(GPIOA, GPIO_PIN_4);

    gpio_init.Pin = SW_ISET_PIN;
    GPIO_InitPeripheral(SW_ISET_PORT, &gpio_init);
    GPIO_ResetBits(SW_ISET_PORT, SW_ISET_PIN);

    gpio_init.GPIO_Mode = GPIO_MODE_INPUT;
    gpio_init.GPIO_Pull = GPIO_PULL_UP;
    gpio_init.Pin       = GPIO_PIN_14 | GPIO_PIN_15;
    GPIO_InitPeripheral(GPIOC, &gpio_init);

    gpio_init.Pin       = SW_BUTTON_PIN;
    GPIO_InitPeripheral(SW_BUTTON_PORT, &gpio_init);

    gpio_init.Pin       = SW_CHRG_PIN;
    GPIO_InitPeripheral(SW_CHRG_PORT, &gpio_init);

    gpio_init.Pin       = SW_MIC_PIN;
    GPIO_InitPeripheral(SW_MIC_PORT, &gpio_init);
    /* Re-apply pull-down explicitly for active-HIGH MIC */
    gpio_init.GPIO_Pull = GPIO_PULL_DOWN;
    GPIO_InitPeripheral(SW_MIC_PORT, &gpio_init);

    /* Allow LCD + Flash power rail and Q5 divider to stabilize before peripheral init */
    Delay(20);
    sleep_feed_watchdog();

    /* 4. Reinitialize ADC, DMA, SPI2 Flash, SPI1 LCD, Backlight PWM, MOSFET PWM, TIM6, EXTI */
    VoltageMonitor_Init();
    dma_init();
    LCD_flash_dma_init();
    sFLASH_Init();
    LCD_init();
    sleep_feed_watchdog();

    PWM_Init(20000);
    PWM_SetDutyCycle(g_saved_backlight_brightness);
    MosfetPWM_Init();
    Button_Init();
    SleepWake_InitExternalInterrupts();

    /* 5. Resume USART1 DMA if it was active before sleep */
    /* 5. Always re-arm the SWD safety window on wake instead of immediately claiming PA13/PA14 */
    SerialRPC_OnWakeFromSleep();

    g_is_ultra_low_power = false;
    g_is_sleeping        = false;
    g_last_activity_ms   = Button_GetTicks();
}

void SleepWake_SetDebugMode(bool enable)
{
    g_debug_mode = enable;
}

bool SleepWake_IsDebugMode(void)
{
    return g_debug_mode;
}
