/**
 * @file iwdg.h
 * @brief Independent Watchdog Timer driver for N32G031
 */

#ifndef __IWDG_H__
#define __IWDG_H__

#include <stdint.h>
#include "n32g031.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Set to 1 to automatically freeze IWDG when CPU is halted by SWD/J-Link */
#define IWDG_FREEZE_ON_DEBUG  1

/* IWDG Key Values */
#define IWDG_KEY_RELOAD    0xAAAA  /* Reload counter */
#define IWDG_KEY_ENABLE    0xCCCC  /* Enable IWDG */
#define IWDG_KEY_ACCESS    0x5555  /* Enable register access */

/* IWDG Prescaler Values */
typedef enum {
    IWDG_PRESCALER_4   = 0x00,  /* Divider /4   - Max timeout ~410ms @ 40kHz LSI */
    IWDG_PRESCALER_8   = 0x01,  /* Divider /8   - Max timeout ~820ms @ 40kHz LSI */
    IWDG_PRESCALER_16  = 0x02,  /* Divider /16  - Max timeout ~1.64s @ 40kHz LSI */
    IWDG_PRESCALER_32  = 0x03,  /* Divider /32  - Max timeout ~3.28s @ 40kHz LSI */
    IWDG_PRESCALER_64  = 0x04,  /* Divider /64  - Max timeout ~6.55s @ 40kHz LSI */
    IWDG_PRESCALER_128 = 0x05,  /* Divider /128 - Max timeout ~13.1s @ 40kHz LSI */
    IWDG_PRESCALER_256 = 0x06   /* Divider /256 - Max timeout ~26.2s @ 40kHz LSI */
} IWDG_Prescaler_Type;

/* Common timeout presets (in milliseconds) */
#define IWDG_TIMEOUT_100MS   100
#define IWDG_TIMEOUT_250MS   250
#define IWDG_TIMEOUT_500MS   500
#define IWDG_TIMEOUT_1S      1000
#define IWDG_TIMEOUT_2S      2000
#define IWDG_TIMEOUT_5S      5000
#define IWDG_TIMEOUT_10S     10000
#define IWDG_TIMEOUT_MAX     26000

/**
 * @brief Initialize IWDG with specified timeout in milliseconds (10..26000ms)
 * @note LSI assumed 40kHz (actual 30-60kHz). Once started, only MCU reset stops IWDG.
 */
void IWDG_Init(uint32_t timeout_ms);

/**
 * @brief Initialize IWDG with custom prescaler and reload values (reload 1..4095)
 */
void IWDG_InitCustom(IWDG_Prescaler_Type prescaler, uint16_t reload);

/**
 * @brief Feed/refresh the watchdog timer
 */
void IWDG_Feed(void);

/**
 * @brief Force an immediate MCU reset via watchdog (~100us)
 */
void IWDG_ForceReset(void);

/**
 * @brief Check if last reset was caused by IWDG (clears reset flags if true)
 */
uint8_t IWDG_WasResetCausedByWatchdog(void);

/**
 * @brief Calculate optimal prescaler and reload for desired timeout
 * @return Actual achieved timeout in milliseconds (at nominal 40kHz LSI)
 */
uint32_t IWDG_CalculateTimings(uint32_t timeout_ms, IWDG_Prescaler_Type *prescaler, uint16_t *reload);

/**
 * @brief Check if IWDG is currently running
 */
uint8_t IWDG_IsEnabled(void);

/**
 * @brief Configure whether IWDG freezes when Cortex-M0 is halted over SWD
 * @param enable 1 to freeze IWDG on debug halt (recommended), 0 to keep ticking
 */
void IWDG_FreezeOnDebug(uint8_t enable);

/**
 * @brief Reconfigure running watchdog timeout in milliseconds
 */
void IWDG_ExtendTimeout(uint32_t extended_timeout_ms);

/**
 * @brief Feed watchdog and temporarily extend timeout if critical section exceeds current timeout
 */
void IWDG_EnterCriticalSection(uint32_t critical_section_duration_ms);

/**
 * @brief Feed watchdog and restore previous timeout if extended by IWDG_EnterCriticalSection()
 */
void IWDG_ExitCriticalSection(void);

/**
 * @brief Prevent subsequent IWDG_Init() calls (no effect if already running)
 */
void IWDG_Suspend(void);

/**
 * @brief Re-allow subsequent IWDG_Init() calls
 */
void IWDG_Resume(void);

#ifdef __cplusplus
}
#endif

#endif /* __IWDG_H__ */
