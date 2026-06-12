#ifndef ADC_H
#define ADC_H

#include <stdint.h>
#include "stm32f4xx.h"

/*
 * ADC channel numbers (correspond to GPIO pins on ADC1):
 *   IN0=PA0  IN1=PA1  IN2=PA2  IN3=PA3  IN4=PA4  IN5=PA5
 *   IN6=PA6  IN7=PA7  IN8=PB0  IN9=PB1
 *   IN10=PC0 IN11=PC1 IN12=PC2 IN13=PC3 IN14=PC4 IN15=PC5
 *   IN16 = internal temperature sensor
 *   IN17 = internal Vrefint (~1.21 V)
 */
#define ADC_CH_TEMP    16U
#define ADC_CH_VREFINT 17U

/*
 * Initialize ADC1 in continuous scan mode with DMA.
 *
 *   channels     — array of channel numbers to convert (IN0-IN17)
 *   num_channels — length of channels[] (1-16)
 *   buf          — caller-allocated buffer of num_channels uint16_t values;
 *                  DMA writes results here in circular mode. Buffer must
 *                  remain valid for the lifetime of the ADC operation.
 *
 * DMA2 Stream0 Channel0 (the fixed mapping for ADC1) is used.
 * ADC clock = APB2 / 4 = 84 / 4 = 21 MHz (within 36 MHz max).
 *
 * After return the ADC is converting continuously; buf[i] is always
 * the most recent result for channels[i].
 */
void adc_dma_init(const uint8_t *channels, uint8_t num_channels, uint16_t *buf);

/*
 * Read the last DMA-captured value for channel_index (0-based index into
 * the channels[] array passed to adc_dma_init).
 */
uint16_t adc_get_value(uint8_t channel_index);

/*
 * Convert a raw ADC reading to millivolts.
 * Assumes VREF+ = 3300 mV and 12-bit resolution (0-4095).
 */
static inline uint32_t adc_to_mv(uint16_t raw) {
    return (uint32_t)raw * 3300U / 4095U;
}

/*
 * Convert the raw temperature sensor reading to degrees Celsius × 10
 * (e.g., 253 = 25.3 °C) to avoid floating-point.
 * Uses the typical calibration constants from STM32F407 datasheet §5.3.21:
 *   V25 = 0.76 V, Avg_Slope = 2.5 mV/°C.
 */
static inline int32_t adc_temp_celsius_x10(uint16_t raw) {
    /* VSENSE in mV = raw × 3300 / 4095 */
    int32_t vsense_mv = (int32_t)((uint32_t)raw * 3300U / 4095U);
    /* T = ((V25 - VSENSE) / slope) + 25 = ((760 - vsense_mv) / 2.5) + 25 */
    /* ×10 to stay integer: ((760 - vsense_mv) * 10) / 25 + 250 */
    return ((760 - vsense_mv) * 10 / 25) + 250;
}

#endif /* ADC_H */
