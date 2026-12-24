/**
 * @file adc.h
 * @brief ADC voltage & battery measurement for N32G031K8
 */

#ifndef __ADC_H__
#define __ADC_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief ADC measurements structure (accessible by debugger)
 *
 * Board analog pin mapping (from stock firmware FUN_08005f20 / FUN_08000a64):
 *   CH1  (PA1) : Coil 1 / Heater 1 voltage sense
 *   CH2  (PA2) : Coil 2 / Heater 2 voltage sense
 *   CH10 (PB2) : Battery voltage monitor (1:1 resistor divider)
 *   CH13 (Int) : Internal 1.20V bandgap reference (VREFINT)
 */
typedef struct {
    uint16_t ch1_coil1_sense;  /* PA1  (CH1)  raw 12-bit ADC */
    uint16_t ch2_coil2_sense;  /* PA2  (CH2)  raw 12-bit ADC */
    uint16_t ch10_batt_raw;    /* PB2  (CH10) raw 12-bit ADC (trimmed mean) */
    uint16_t ch13_vref_raw;    /* VREF (CH13) raw 12-bit ADC (trimmed mean) */
    uint16_t vdd_mv;           /* Calculated VDD rail in mV */
    uint16_t batt_mv;          /* Calculated battery voltage in mV */
    uint8_t  batt_percent;     /* Estimated battery percentage (0-100%) */
} ADC_MeasurementsType;

extern volatile ADC_MeasurementsType g_adc_measurements;

void     ADC_MeasureInit(void);
void     ADC_MeasureReadChannels(void);
uint16_t ADC_MeasureReadChannel(uint8_t channel);
uint16_t ADC_ReadBatteryMv(void);
uint8_t  ADC_GetBatteryPercent(uint16_t batt_mv);
uint16_t ADC_MeasureConvertToVoltage(uint16_t adc_value);

#ifdef __cplusplus
}
#endif

#endif /* __ADC_H__ */
