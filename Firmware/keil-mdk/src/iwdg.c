/**
 * @file iwdg.c
 * @brief Independent Watchdog Timer driver implementation for N32G031
 */

#include "iwdg.h"
#include "n32g031_rcc.h"

/* LSI oscillator frequency (conservative upper bound for feed margin; typical 32-40 kHz) */
#define LSI_FREQ_HZ             40000UL
#define LSI_TICKS_PER_MS        (LSI_FREQ_HZ / 1000UL)
#define IWDG_MAX_TIMEOUT_MS     26208UL
#define IWDG_WAIT_LIMIT         200000UL

/* N32G031 DBG_CTRL register at PWR + 0x30 (bit 8 = IWDGSTP) */
#define REG_PWR_DBG_CTRL        (*(volatile uint32_t *)((uintptr_t)PWR + 0x30UL))
#define DBG_CTRL_IWDGSTP_BIT    (1UL << 8)

/* State tracking */
static uint8_t  g_iwdg_suspended         = 0U;
static uint8_t  g_iwdg_enabled           = 0U;
static uint32_t g_iwdg_current_timeout   = 0U;
static uint32_t g_iwdg_saved_timeout     = 0U;

static const uint32_t k_prescaler_div[7] = { 4UL, 8UL, 16UL, 32UL, 64UL, 128UL, 256UL };

/**
 * @brief Ensure LSI is enabled and ready before touching IWDG registers
 */
static void IWDG_EnsureLsiReady(void)
{
    uint32_t timeout = IWDG_WAIT_LIMIT;

    RCC_EnableLsi(ENABLE);
    while ((RCC_GetFlagStatus(RCC_LSCTRL_FLAG_LSIRD) == RESET) && --timeout) {}
}

/**
 * @brief Bounded wait for IWDG PVU / CRVU update flags to clear
 */
static void IWDG_WaitForUpdate(void)
{
    uint32_t timeout = IWDG_WAIT_LIMIT;

    while (((IWDG->STS & (IWDG_STS_PVU | IWDG_STS_CRVU)) != 0UL) && --timeout) {}
}

/**
 * @brief Configure DBG_CTRL.IWDGSTP without leaving PWR clock enabled (avoids LCD DMA conflict)
 */
void IWDG_FreezeOnDebug(uint8_t enable)
{
    RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_PWR, ENABLE);

    if (enable)
    {
        REG_PWR_DBG_CTRL |= DBG_CTRL_IWDGSTP_BIT;
    }
    else
    {
        REG_PWR_DBG_CTRL &= ~DBG_CTRL_IWDGSTP_BIT;
    }

    RCC_EnableAPB1PeriphClk(RCC_APB1_PERIPH_PWR, DISABLE);
}

/**
 * @brief Calculate optimal prescaler and reload for desired timeout (overflow-safe)
 */
uint32_t IWDG_CalculateTimings(uint32_t timeout_ms, IWDG_Prescaler_Type *prescaler, uint16_t *reload)
{
    if (timeout_ms == 0UL)
    {
        timeout_ms = 1UL;
    }
    if (timeout_ms > IWDG_MAX_TIMEOUT_MS)
    {
        timeout_ms = IWDG_MAX_TIMEOUT_MS;
    }

    uint32_t timeout_ticks = timeout_ms * LSI_TICKS_PER_MS;

    for (uint8_t i = 0U; i < 7U; i++)
    {
        uint32_t div          = k_prescaler_div[i];
        uint32_t reload_value = (timeout_ticks + (div - 1UL)) / div; /* Round up */

        if (reload_value < 1UL)
        {
            reload_value = 1UL;
        }

        if (reload_value <= 4095UL)
        {
            *prescaler = (IWDG_Prescaler_Type)i;
            *reload    = (uint16_t)reload_value;
            return (reload_value * div) / LSI_TICKS_PER_MS;
        }
    }

    *prescaler = IWDG_PRESCALER_256;
    *reload    = 4095U;
    return (4095UL * 256UL) / LSI_TICKS_PER_MS;
}

/**
 * @brief Initialize IWDG with specified timeout in milliseconds
 */
void IWDG_Init(uint32_t timeout_ms)
{
    if (g_iwdg_suspended)
    {
        return;
    }

    IWDG_Prescaler_Type prescaler;
    uint16_t reload;

    IWDG_CalculateTimings(timeout_ms, &prescaler, &reload);
    IWDG_InitCustom(prescaler, reload);
}

/**
 * @brief Initialize IWDG with custom prescaler and reload values
 */
void IWDG_InitCustom(IWDG_Prescaler_Type prescaler, uint16_t reload)
{
    if (g_iwdg_suspended)
    {
        return;
    }

    if ((uint8_t)prescaler > (uint8_t)IWDG_PRESCALER_256)
    {
        prescaler = IWDG_PRESCALER_256;
    }
    if (reload == 0U)
    {
        reload = 1U;
    }
    else if (reload > 4095U)
    {
        reload = 4095U;
    }

    /* Guarantee LSI is running before polling/updating IWDG registers */
    IWDG_EnsureLsiReady();

#if IWDG_FREEZE_ON_DEBUG
    IWDG_FreezeOnDebug(1U);
#endif

    /* Wait for any prior register sync before writing new values */
    IWDG_WaitForUpdate();

    IWDG->KEY    = IWDG_KEY_ACCESS;
    IWDG->PREDIV = (uint32_t)prescaler;
    IWDG->RELV   = reload;

    IWDG_WaitForUpdate();

    IWDG->KEY = IWDG_KEY_RELOAD;
    IWDG->KEY = IWDG_KEY_ENABLE;

    g_iwdg_enabled         = 1U;
    g_iwdg_current_timeout = ((uint32_t)reload * k_prescaler_div[(uint8_t)prescaler]) / LSI_TICKS_PER_MS;
}

/**
 * @brief Feed/refresh the watchdog timer
 */
void IWDG_Feed(void)
{
    IWDG->KEY = IWDG_KEY_RELOAD;
}

/**
 * @brief Force an immediate MCU reset via watchdog (~100us)
 */
void IWDG_ForceReset(void)
{
    IWDG_EnsureLsiReady();
    IWDG_FreezeOnDebug(0U); /* Ensure reset fires even if debugger is attached */
    IWDG_WaitForUpdate();

    IWDG->KEY    = IWDG_KEY_ACCESS;
    IWDG->PREDIV = (uint32_t)IWDG_PRESCALER_4;
    IWDG->RELV   = 1U;

    IWDG_WaitForUpdate();

    /* Must RELOAD so an already-running long counter immediately drops to 1 */
    IWDG->KEY = IWDG_KEY_RELOAD;
    IWDG->KEY = IWDG_KEY_ENABLE;

    while (1)
    {
        /* Wait for hardware reset */
    }
}

/**
 * @brief Check if last reset was caused by IWDG
 */
uint8_t IWDG_WasResetCausedByWatchdog(void)
{
    if ((RCC->CTRLSTS & RCC_CTRLSTS_IWDGRSTF) != 0UL)
    {
        RCC->CTRLSTS |= RCC_CTRLSTS_RMRSTF;
        return 1U;
    }

    return 0U;
}

uint8_t IWDG_IsEnabled(void)
{
    return g_iwdg_enabled;
}

/**
 * @brief Reconfigure running watchdog timeout in milliseconds
 */
void IWDG_ExtendTimeout(uint32_t extended_timeout_ms)
{
    if (!g_iwdg_enabled)
    {
        return;
    }

    IWDG_Prescaler_Type prescaler;
    uint16_t reload;
    uint32_t actual_ms = IWDG_CalculateTimings(extended_timeout_ms, &prescaler, &reload);

    IWDG_WaitForUpdate();

    IWDG->KEY    = IWDG_KEY_ACCESS;
    IWDG->PREDIV = (uint32_t)prescaler;
    IWDG->RELV   = reload;

    IWDG_WaitForUpdate();

    IWDG->KEY              = IWDG_KEY_RELOAD;
    g_iwdg_current_timeout = actual_ms;
}

/**
 * @brief Feed watchdog and extend timeout only if the critical section exceeds current timeout
 */
void IWDG_EnterCriticalSection(uint32_t critical_section_duration_ms)
{
    if (!g_iwdg_enabled)
    {
        return;
    }

    IWDG_Feed();

    /* Add 25% margin without overflowing */
    uint32_t required_timeout = (critical_section_duration_ms > (IWDG_MAX_TIMEOUT_MS - 6000UL))
                                ? IWDG_MAX_TIMEOUT_MS
                                : (critical_section_duration_ms + (critical_section_duration_ms / 4UL));

    if (required_timeout > g_iwdg_current_timeout)
    {
        if (g_iwdg_saved_timeout == 0UL)
        {
            g_iwdg_saved_timeout = g_iwdg_current_timeout;
        }
        IWDG_ExtendTimeout(required_timeout);
    }
}

/**
 * @brief Feed watchdog and restore original timeout if extended
 */
void IWDG_ExitCriticalSection(void)
{
    if (!g_iwdg_enabled)
    {
        return;
    }

    if (g_iwdg_saved_timeout != 0UL)
    {
        uint32_t restore_ms  = g_iwdg_saved_timeout;
        g_iwdg_saved_timeout = 0UL;
        IWDG_ExtendTimeout(restore_ms);
    }
    else
    {
        IWDG_Feed();
    }
}

void IWDG_Suspend(void)
{
    g_iwdg_suspended = 1U;
}

void IWDG_Resume(void)
{
    g_iwdg_suspended = 0U;
}
