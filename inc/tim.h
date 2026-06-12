#ifndef TIM_H
#define TIM_H

#include <stdint.h>
#include "stm32f4xx.h"

/*
 * Initialize a general-purpose timer for PWM generation.
 *
 * All APB1 timers (TIM2-7, TIM12-14) run at 2×APB1 = 84 MHz when
 * the APB1 prescaler is not 1. APB2 timers run at 2×APB2 = 168 MHz.
 * The driver reads SystemCoreClock and computes the correct timer clock.
 *
 * PWM frequency = timer_clock / ((psc+1) × (arr+1))
 *
 * After calling tim_pwm_init, all four channels are in PWM Mode 1
 * with the channel output disabled (CCR=0). Call tim_pwm_set_duty to
 * drive each channel.
 */

/* Channels 1-4 for TIM2/3/4/5 */
#define TIM_CH1  0U
#define TIM_CH2  1U
#define TIM_CH3  2U
#define TIM_CH4  3U

/*
 * Configure timer for 4-channel PWM.
 *   tim     — TIM2, TIM3, or TIM4 (must be general-purpose, 4-channel)
 *   psc     — prescaler register value (0 = ÷1)
 *   arr     — auto-reload register value; sets period length
 *
 * Example (TIM4, 84 MHz timer clock, 1 kHz PWM, 1000-step resolution):
 *   psc = 84-1 = 83  → timer ticks at 1 MHz
 *   arr = 1000-1     → period = 1000 ticks = 1 ms (1 kHz)
 */
void    tim_pwm_init(TIM_TypeDef *tim, uint32_t psc, uint32_t arr);

/*
 * Set the duty cycle for one channel.
 *   channel — TIM_CH1 … TIM_CH4 (0-based)
 *   duty    — CCR value (0 = 0% off, arr = 100% on, values > arr clamp to 100%)
 */
void    tim_pwm_set_duty(TIM_TypeDef *tim, uint8_t channel, uint32_t duty);

/* Enable / disable a specific channel output (CCxE bit in CCER). */
void    tim_pwm_channel_enable(TIM_TypeDef *tim, uint8_t channel, uint8_t en);

#endif /* TIM_H */
