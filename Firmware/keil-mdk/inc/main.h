/*****************************************************************************
 * Copyright (c) 2024, Ben Kozlowski
 *
 * ****************************************************************************
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * version 2 as published by the Free Software Foundation.

 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 * ****************************************************************************/

/**
 * @file main.h
 * @author Ben Kozlowski
 * @version v1.0.0
 *
 * @copyright Copyright (c) 2024, Ben Kozlowski.
 */
#ifndef __MAIN_H__
#define __MAIN_H__

#ifdef __cplusplus
extern "C" {
#endif


#include "n32g031_it.h"
#include "spi_flash.h"
#include "nv3029.h"

typedef struct {
    uint32_t magic0;            /* 0x53435452 "RTCS" */
    uint32_t magic1;            /* 0x21434E59 "YNC!" */
    uint8_t  year;              /* 0..99 (2000 + year) */
    uint8_t  month;             /* 1..12 */
    uint8_t  day;               /* 1..31 */
    uint8_t  hour;              /* 0..23 */
    uint8_t  min;               /* 0..59 */
    uint8_t  sec;               /* 0..59 */
    uint8_t  weekday;           /* 1..7 */
    volatile uint8_t apply_flag;/* 1 = pending sync from SWD */
} RtcSyncMailbox_t;

extern volatile RtcSyncMailbox_t g_rtc_sync;

void rtcSetup(void);
bool rtcSetDateTime(uint8_t year, uint8_t month, uint8_t day,
                    uint8_t hour, uint8_t min, uint8_t sec, uint8_t weekday);
void rtcGetDateTime(uint8_t *year, uint8_t *month, uint8_t *day,
                    uint8_t *hour, uint8_t *min, uint8_t *sec);

extern uint8_t spi_rx_data_04[4];
extern uint8_t spi_rx_data_d3[4];

void setup(void);
void mainScreen(void);
int main(void);
void Delay(volatile uint32_t count);
void GPIO_Init(GPIO_Module* GPIOx, uint16_t Pin, uint32_t GpioMode);
void GPIO_Off(GPIO_Module *GPIOx, uint16_t Pin);
void GPIO_On(GPIO_Module* GPIOx, uint16_t Pin);

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H__ */
/**
 * @}
 */

/**
 * @}
 */

/**
 * @}
 */
