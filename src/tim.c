#include "tim.h"

/* Enable the APBx clock for the given timer instance. */
static void enable_tim_clock(TIM_TypeDef *tim)
{
    /* APB1 timers: TIM2-7, TIM12-14 (base < 0x40010000) */
    /* APB2 timers: TIM1, TIM8-11   (base >= 0x40010000) */
    if      (tim == TIM2)  { RCC->APB1ENR |= RCC_APB1ENR_TIM2EN;  (void)RCC->APB1ENR; }
    else if (tim == TIM3)  { RCC->APB1ENR |= RCC_APB1ENR_TIM3EN;  (void)RCC->APB1ENR; }
    else if (tim == TIM4)  { RCC->APB1ENR |= RCC_APB1ENR_TIM4EN;  (void)RCC->APB1ENR; }
    else if (tim == TIM5)  { RCC->APB1ENR |= RCC_APB1ENR_TIM5EN;  (void)RCC->APB1ENR; }
    else if (tim == TIM1)  { RCC->APB2ENR |= RCC_APB2ENR_TIM1EN;  (void)RCC->APB2ENR; }
    else if (tim == TIM8)  { RCC->APB2ENR |= RCC_APB2ENR_TIM8EN;  (void)RCC->APB2ENR; }
}

void tim_pwm_init(TIM_TypeDef *tim, uint32_t psc, uint32_t arr)
{
    enable_tim_clock(tim);

    /*
     * Step 1: Stop the counter and reset the control registers to a
     * known state before configuring. CEN=0 (counter disabled).
     */
    tim->CR1  = 0U;
    tim->CR2  = 0U;
    tim->SMCR = 0U;

    /*
     * Step 2: Set the prescaler and auto-reload.
     *
     * Timer tick frequency = timer_clock / (PSC + 1).
     * PWM period           = tick_period × (ARR + 1).
     *
     * ARR is buffered (ARPE=1 in CR1) so changes to ARR take effect at
     * the next update event rather than immediately mid-period. Without
     * ARPE, reducing ARR while the counter is above the new value causes
     * the counter to count past ARR until the next overflow.
     */
    tim->PSC = psc;
    tim->ARR = arr;
    tim->CR1 |= TIM_CR1_ARPE;   /* enable ARR preload buffer */

    /*
     * Step 3: Configure all four channels for PWM Mode 1.
     *
     * PWM Mode 1: output is HIGH while counter < CCR, LOW when counter ≥ CCR.
     * OCXM[2:0] = 110 in CCMRx for mode 1.
     * OCxPE = 1: CCR preload enabled so CCR changes take effect at next UEV.
     *
     * CCMR1 controls CH1 (bits 0:7) and CH2 (bits 8:15).
     * CCMR2 controls CH3 (bits 0:7) and CH4 (bits 8:15).
     */
    tim->CCMR1 = TIM_CCMR1_OC1M_2 | TIM_CCMR1_OC1M_1 | TIM_CCMR1_OC1PE  /* CH1 */
               | TIM_CCMR1_OC2M_2 | TIM_CCMR1_OC2M_1 | TIM_CCMR1_OC2PE; /* CH2 */
    tim->CCMR2 = TIM_CCMR2_OC3M_2 | TIM_CCMR2_OC3M_1 | TIM_CCMR2_OC3PE  /* CH3 */
               | TIM_CCMR2_OC4M_2 | TIM_CCMR2_OC4M_1 | TIM_CCMR2_OC4PE; /* CH4 */

    /*
     * Step 4: Enable all four channel outputs via CCER.
     * CCxE = 1 enables the output on the physical pin.
     * Polarity defaults to active-high (CCxP=0).
     */
    tim->CCER = TIM_CCER_CC1E | TIM_CCER_CC2E | TIM_CCER_CC3E | TIM_CCER_CC4E;

    /*
     * Step 4b: Advanced timers (TIM1, TIM8) have a Break and Dead-Time
     * Register (BDTR) with a Main Output Enable (MOE) bit that acts as a
     * master gate over all channel outputs. Unlike general-purpose timers,
     * CCxE alone is not sufficient — the outputs remain tristated until
     * MOE=1. General-purpose timers (TIM2-5) do not have BDTR; this
     * write is skipped for them to avoid accessing a non-existent register.
     */
    if (tim == TIM1 || tim == TIM8)
        tim->BDTR |= TIM_BDTR_MOE;

    /* Duty cycle starts at 0 (output low). */
    tim->CCR1 = 0U;
    tim->CCR2 = 0U;
    tim->CCR3 = 0U;
    tim->CCR4 = 0U;

    /*
     * Step 5: Generate an update event (UG bit) to preload PSC and ARR
     * into the shadow registers immediately. Without this, the first
     * period uses whatever was previously in the shadow registers (often
     * reset-default = 0, which would give a single very short period
     * before the real configuration kicks in).
     */
    tim->EGR = TIM_EGR_UG;

    /*
     * Step 6: Start the counter (CEN=1).
     * The counter is free-running; PWM waveforms appear on the output pins
     * as soon as channels are enabled with the GPIO set to the correct AF.
     */
    tim->CR1 |= TIM_CR1_CEN;
}

void tim_pwm_set_duty(TIM_TypeDef *tim, uint8_t channel, uint32_t duty)
{
    /*
     * CCR is double-buffered (preload enabled in CCMR). The new value
     * takes effect at the next counter update event (UEV), which happens
     * at every ARR overflow. This prevents glitches caused by changing
     * the compare value while the counter is between old and new CCR.
     */
    switch (channel) {
        case TIM_CH1: tim->CCR1 = duty; break;
        case TIM_CH2: tim->CCR2 = duty; break;
        case TIM_CH3: tim->CCR3 = duty; break;
        case TIM_CH4: tim->CCR4 = duty; break;
        default: break;
    }
}

void tim_pwm_channel_enable(TIM_TypeDef *tim, uint8_t channel, uint8_t en)
{
    uint32_t mask = (1U << (channel * 4U));  /* CC1E=bit0, CC2E=bit4, etc. */
    if (en)
        tim->CCER |=  mask;
    else
        tim->CCER &= ~mask;
}
