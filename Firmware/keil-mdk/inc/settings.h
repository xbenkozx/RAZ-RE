#ifndef SETTINGS_H
#define SETTINGS_H

#include <stdint.h>
#include <stdbool.h>

/* Persistent settings stored in the final 4 KB SPI Flash sector (0x3FF000) */
#define SETTINGS_FLASH_ADDR   0x3FF000UL
#define SETTINGS_MAGIC        0x31544553UL /* "SET1" */
#define SETTINGS_VERSION      1U
typedef enum {
    TV_MODE_OFF  = 0U,
    TV_MODE_AUTO = 1U,  /* Fires at configured PWM only while PA3 (MIC) is HIGH */
    TV_MODE_ON   = 2U   /* Static ON while awake; resets to OFF on sleep/boot   */
} TvOutMode_t;

void        Settings_ServiceMicAuto(bool low_batt_lockout);
TvOutMode_t Settings_GetTv1Mode(void);
TvOutMode_t Settings_GetTv2Mode(void);

void     Settings_Init(void);
void     Settings_Save(void);

void     Settings_Enter(void);
void     Settings_Exit(bool save);
bool     Settings_IsActive(void);

void     Settings_NextItem(void);
void     Settings_Adjust(int8_t delta);
void     Settings_Update(void);

/* Live setting getters */
uint8_t  Settings_GetBrightnessPct(void);
uint16_t Settings_GetMainSleepSec(void);
uint16_t Settings_GetGallerySleepSec(void);
uint16_t Settings_GetSerialSleepSec(void); /* 0 = NEVER (infinity) */
bool     Settings_IsOneWireEnabled(void);
bool     Settings_IsBoot2WireEnabled(void);

/* Safety helper: turns off all manual MOSFET / GPIO outputs */
void     Settings_ApplyOutputsOff(void);

#endif /* SETTINGS_H */
