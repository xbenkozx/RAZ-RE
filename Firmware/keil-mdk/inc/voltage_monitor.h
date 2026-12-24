/**
 * @file voltage_monitor.h
 * @brief High-level voltage, battery, and die temperature monitoring for N32G031K8
 *
 * Wraps adc.h/adc.c to sample board analog rails and expose live millivolt
 * and temperature values in g_voltage_readings for debugging and telemetry.
 */

#ifndef __VOLTAGE_MONITOR_H__
#define __VOLTAGE_MONITOR_H__

#include <stdint.h>
#include "n32g031.h"
#include "adc.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Coil / heater drive pins (TIM8_CH1 on PA5, TIM1_CH3 on PB8 in stock firmware) */
#define TV1_PIN     GPIOA, GPIO_PIN_5
#define TV2_PIN     GPIOB, GPIO_PIN_8

/**
 * @brief Live board voltage and temperature readings (accessible by debugger)
 *
 * All voltages are scaled to millivolts using the live VDD measured from
 * the internal 1.20 V bandgap reference (CH13).
 */
typedef struct {
    uint16_t pa0_mv;            /* PA0 (CH0)  - Spare analog input (mV) */
    uint16_t pa1_tv1_mv;        /* PA1 (CH1)  - TV1 / Coil 1 sense, 1:1 divider x2 (mV) */
    uint16_t pa2_tv2_mv;        /* PA2 (CH2)  - TV2 / Coil 2 sense, 1:1 divider x2 (mV) */
    uint16_t batt_mv;           /* PB2 (CH10) - Battery voltage, 1:1 divider x2 (mV) */
    uint16_t vdd_mv;            /* CH13 (VBG) - Live MCU VDD rail (mV) */
    uint8_t  batt_percent;      /* Estimated battery state of charge (0-100%) */
    int16_t  temp_c_x100;       /* CH12       - Internal die temperature in 0.01 C (2500 = 25.00 C) */
} VoltageReadings;

/**
 * @brief Global volatile voltage readings (accessible from debugger)
 */
extern volatile VoltageReadings g_voltage_readings;

/**
 * @brief Initialize ADC, internal temperature sensor, and analog GPIO pins
 */
void VoltageMonitor_Init(void);

/**
 * @brief Sample battery, VDD, coil senses, PA0, and internal temperature
 */
void VoltageMonitor_UpdateReadings(void);

/**
 * @brief Read a single raw 12-bit ADC channel
 * @param channel ADC channel number (0-11 external, 12 = Temp, 13 = VREFINT)
 * @return Raw 12-bit ADC value (0-4095)
 */
uint16_t VoltageMonitor_ReadChannel(uint8_t channel);

/**
 * @brief Convert raw 12-bit ADC value to millivolts using live VDD
 * @param adc_value Raw 12-bit ADC value (0-4095)
 * @return Voltage in millivolts
 */
uint16_t VoltageMonitor_ConvertToMillivolts(uint16_t adc_value);

extern void GPIO_Off(GPIO_Module *GPIOx, uint16_t Pin);
extern void GPIO_On(GPIO_Module *GPIOx, uint16_t Pin);
extern void Delay(volatile uint32_t count);

#ifdef __cplusplus
}
#endif

#endif /* __VOLTAGE_MONITOR_H__ */
