/**
 * @file adc.c
 * @brief Low-jitter ADC driver for N32G031K8 using Nations StdPeriph SDK symbols
 *
 * Uses 239.5-cycle sampling, channel-switch discard reads, and an 18-sample
 * trimmed mean (drop min & max, average 16) spanning >10 cycles of the 20kHz
 * backlight PWM to cancel switching ripple and S/H cross-talk.
 */

#include "adc.h"
#include "n32g031.h"
#include "n32g031_adc.h"
#include "n32g031_rcc.h"
#include "n32g031_gpio.h"

volatile ADC_MeasurementsType g_adc_measurements = {0};

/* N32G031 ADC channels using SDK macros */
#define ADC_BOARD_CH_COIL1      ADC_CH_1   /* PA1 */
#define ADC_BOARD_CH_COIL2      ADC_CH_2   /* PA2 */
#define ADC_BOARD_CH_BATT       ADC_CH_10  /* PB2 */
#define ADC_BOARD_CH_VREFINT    ADC_CH_13  /* Internal 1.20V bandgap */

/* Prefer longest sample time (~31.5us @ 8MHz) for high-impedance VREFINT & TEMP */
#if defined(ADC_SAMP_TIME_239CYCLES5)
  #define ADC_BOARD_SAMP_TIME   ADC_SAMP_TIME_239CYCLES5
#elif defined(ADC_SAMP_TIME_120CYCLES5)
  #define ADC_BOARD_SAMP_TIME   ADC_SAMP_TIME_120CYCLES5
#elif defined(ADC_SAMP_TIME_56CYCLES5)
  #define ADC_BOARD_SAMP_TIME   ADC_SAMP_TIME_56CYCLES5
#else
  #define ADC_BOARD_SAMP_TIME   ((uint8_t)0x09U)
#endif

/* Guard SDK flag macro spelling across N32G031 DFP revisions */
#if defined(ADC_FLAG_PD_RDY)
  #define ADC_BOARD_FLAG_PDRDY  ADC_FLAG_PD_RDY
#elif defined(ADC_FLAG_PDRDY)
  #define ADC_BOARD_FLAG_PDRDY  ADC_FLAG_PDRDY
#else
  #define ADC_BOARD_FLAG_PDRDY  ((uint8_t)0x40U)
#endif

#if defined(RCC_AHB_PERIPH_ADC)
  #define ADC_BOARD_AHB_CLK     RCC_AHB_PERIPH_ADC
#else
  #define ADC_BOARD_AHB_CLK     RCC_AHBPCLKEN_ADCEN
#endif

#define ADC_TIMEOUT_LOOPS       100000UL
#define ADC_DISCARD_SAMPLES     2U     /* Discard after switching mux channel */
#define ADC_BURST_SAMPLES       18U    /* 18 - min - max = 16 samples (exact >> 4) */

/**
 * @brief Trigger one conversion on the already-selected regular channel
 */
static uint16_t adc_read_selected_once(void)
{
    uint32_t timeout = ADC_TIMEOUT_LOOPS;

    ADC_ClearFlag(ADC, ADC_FLAG_ENDC);
    ADC_EnableSoftwareStartConv(ADC, ENABLE);

    while ((ADC_GetFlagStatus(ADC, ADC_FLAG_ENDC) == RESET) && --timeout) {}
    if (timeout == 0UL) {
        return 0U;
    }

    ADC_ClearFlag(ADC, ADC_FLAG_ENDC);
    return (uint16_t)(ADC_GetDat(ADC) & 0x0FFFU);
}

/**
 * @brief Read a burst of samples on one channel, discarding initial S/H settle reads
 *        and dropping the min/max outliers (stock median_avg_u16 concept, O(N))
 * @param channel        ADC channel (ADC_CH_0..ADC_CH_13)
 * @param keep_pow2_cnt  Number of middle samples to average (must be >= 2; e.g. 4 or 16)
 */
static uint16_t adc_read_channel_trimmed(uint8_t channel, uint8_t keep_cnt)
{
    uint32_t sum = 0UL;
    uint32_t min_val = 0xFFFFUL;
    uint32_t max_val = 0UL;
    uint8_t  total = (uint8_t)(keep_cnt + 2U);

    /* Configure channel & sample time once for the entire burst */
    ADC_ConfigRegularChannel(ADC, channel, 1U, ADC_BOARD_SAMP_TIME);

    /* Discard initial conversions so S/H capacitor settles from prior channel */
    for (uint8_t d = 0U; d < ADC_DISCARD_SAMPLES; d++) {
        (void)adc_read_selected_once();
    }

    for (uint8_t i = 0U; i < total; i++) {
        uint32_t val = adc_read_selected_once();
        sum += val;
        if (val < min_val) min_val = val;
        if (val > max_val) max_val = val;
    }

    return (uint16_t)((sum - min_val - max_val + (keep_cnt / 2U)) / keep_cnt);
}

/**
 * @brief Initialize ADC and analog GPIO pins (PA1, PA2, PB2)
 */
void ADC_MeasureInit(void)
{
    GPIO_InitType gpio_init;
    ADC_InitType  adc_init;
    uint32_t      timeout;

    /* 1. Enable ADC, GPIOA, and GPIOB clocks */
    RCC_EnableAHBPeriphClk(ADC_BOARD_AHB_CLK, ENABLE);
    RCC_EnableAPB2PeriphClk(RCC_APB2_PERIPH_GPIOA | RCC_APB2_PERIPH_GPIOB, ENABLE);

    /* 2. Configure ADC HCLK prescaler (48MHz / 6 = 8MHz) and 1MHz calibration clock */
    ADC_ConfigClk(ADC_CTRL3_CKMOD_AHB, RCC_ADCHCLK_DIV6);
    RCC_ConfigAdc1mClk(RCC_ADC1MCLK_SRC_HSI, RCC_ADC1MCLK_DIV8);

    /* 3. Configure PA1, PA2 (coil senses) and PB2 (battery divider) as analog inputs */
    GPIO_InitStruct(&gpio_init);
    gpio_init.GPIO_Mode = GPIO_MODE_ANALOG;
    gpio_init.Pin       = GPIO_PIN_1 | GPIO_PIN_2;
    GPIO_InitPeripheral(GPIOA, &gpio_init);

    gpio_init.Pin       = GPIO_PIN_2;
    GPIO_InitPeripheral(GPIOB, &gpio_init);

    /* 4. Reset ADC and initialize for single-channel software-triggered regular mode */
    ADC_DeInit(ADC);
    ADC_InitStruct(&adc_init);
    adc_init.MultiChEn      = DISABLE;
    adc_init.ContinueConvEn = DISABLE;
    adc_init.ExtTrigSelect  = ADC_EXT_TRIGCONV_NONE;
    adc_init.DatAlign       = ADC_DAT_ALIGN_R;
    adc_init.ChsNumber      = 1U;
    ADC_Init(ADC, &adc_init);

    /* 5. Enable internal 1.20V VREFINT and power on ADC */
    ADC_EnableVrefint(ENABLE);
    ADC_Enable(ADC, ENABLE);

    /* Brief settle delay before polling RDY / PDRDY */
    for (volatile uint32_t i = 0; i < 400U; i++) {}

    timeout = ADC_TIMEOUT_LOOPS;
    while ((ADC_GetFlagStatusNew(ADC, ADC_FLAG_RDY) == RESET) && --timeout) {}

    timeout = ADC_TIMEOUT_LOOPS;
    while ((ADC_GetFlagStatusNew(ADC, ADC_BOARD_FLAG_PDRDY) != RESET) && --timeout) {}

    /* 6. Run hardware self-calibration via SDK ADC->CTRL2 (bit 2, matches stock FW) */
    ADC->CTRL2 |= (1UL << 2);
    timeout = ADC_TIMEOUT_LOOPS;
    while (((ADC->CTRL2 & (1UL << 2)) != 0UL) && --timeout) {}

    /* 7. Prime VREFINT measurement so g_adc_measurements.vdd_mv is valid immediately */
    uint16_t ref_raw = adc_read_channel_trimmed(ADC_BOARD_CH_VREFINT, 16U);
    g_adc_measurements.ch13_vref_raw = ref_raw;
    if (ref_raw != 0U) {
        g_adc_measurements.vdd_mv = (uint16_t)((1200UL * 4095UL + (ref_raw / 2U)) / ref_raw);
    }
}

/**
 * @brief Read a smoothed 12-bit ADC channel (trimmed mean burst)
 * @param channel ADC channel number (ADC_CH_0..ADC_CH_13)
 * @return Filtered 12-bit ADC value (0-4095)
 */
uint16_t ADC_MeasureReadChannel(uint8_t channel)
{
    /* Use shorter burst on coil pins if pulsed externally, full 16-sample average elsewhere */
    if (channel == ADC_BOARD_CH_COIL1 || channel == ADC_BOARD_CH_COIL2) {
        return adc_read_channel_trimmed(channel, 4U);
    }
    return adc_read_channel_trimmed(channel, 16U);
}

/**
 * @brief Read battery voltage in millivolts using separate settled bursts on
 *        VREFINT (CH13) and BATT (CH10) so the S/H capacitor never cross-talks
 * @return Battery voltage in millivolts (e.g. 4100 for 4.10V)
 */
uint16_t ADC_ReadBatteryMv(void)
{
    uint32_t ref_avg = adc_read_channel_trimmed(ADC_BOARD_CH_VREFINT, 16U);
    uint32_t bat_avg = adc_read_channel_trimmed(ADC_BOARD_CH_BATT,    16U);

    g_adc_measurements.ch13_vref_raw = (uint16_t)ref_avg;
    g_adc_measurements.ch10_batt_raw = (uint16_t)bat_avg;

    if (ref_avg == 0UL) {
        return 0U;
    }

    /* VDD = 1200 mV * 4095 / ref_avg (rounded) */
    g_adc_measurements.vdd_mv = (uint16_t)((1200UL * 4095UL + (ref_avg / 2UL)) / ref_avg);

    /* Battery has a 1:1 divider -> 2 * 1200 mV = 2400 mV */
    return (uint16_t)((2400UL * bat_avg + (ref_avg / 2UL)) / ref_avg);
}

/**
 * @brief Convert battery voltage (mV) to 0-100%
 */
uint8_t ADC_GetBatteryPercent(uint16_t batt_mv)
{
    if (batt_mv <= 3300U) return 0U;
    if (batt_mv >= 4200U) return 100U;
    return (uint8_t)(((uint32_t)(batt_mv - 3300U) * 100UL) / (4200UL - 3300U));
}

/**
 * @brief Read all board ADC channels and update g_adc_measurements
 */
void ADC_MeasureReadChannels(void)
{
    g_adc_measurements.batt_mv         = ADC_ReadBatteryMv();
    g_adc_measurements.batt_percent    = ADC_GetBatteryPercent(g_adc_measurements.batt_mv);
    g_adc_measurements.ch1_coil1_sense = ADC_MeasureReadChannel(ADC_BOARD_CH_COIL1);
    g_adc_measurements.ch2_coil2_sense = ADC_MeasureReadChannel(ADC_BOARD_CH_COIL2);
}

/**
 * @brief Convert a raw 12-bit ADC value to millivolts using live VDD
 */
uint16_t ADC_MeasureConvertToVoltage(uint16_t adc_value)
{
    uint32_t vref_mv = (g_adc_measurements.vdd_mv != 0U) ? g_adc_measurements.vdd_mv : 3300UL;
    return (uint16_t)(((uint32_t)adc_value * vref_mv + 2047UL) / 4095UL);
}
