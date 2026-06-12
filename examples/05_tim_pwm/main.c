#include <stdint.h>
#include "rcc.h"
#include "gpio.h"
#include "systick.h"
#include "tim.h"

/*
 * TIM4 PWM on PD12-15 (LEDs), AF2.
 *
 * TIM4 is on APB1. Since PPRE1 ≠ 1 (÷4), the timer clock is
 * 2 × APB1 = 2 × 42 = 84 MHz (RM0090 §6.2).
 *
 * Configuration:
 *   PSC = 83  → timer tick = 84 MHz / 84 = 1 MHz
 *   ARR = 999 → period = 1000 ticks = 1 ms (1 kHz PWM)
 *   Resolution: CCR ranges 0-999 (0-100% in 0.1% steps)
 *
 * The example smoothly fades each LED with different phases using a
 * sinusoidal-ish triangle wave, demonstrating multi-channel PWM.
 */

static void led_gpio_pwm_init(void)
{
    rcc_gpio_clk_enable(GPIOD);

    /* PD12-15 as TIM4_CH1-CH4 alternate function 2 */
    GPIO_Config_t cfg = {
        .mode  = GPIO_MODE_AF,
        .otype = GPIO_OTYPE_PP,
        .speed = GPIO_SPEED_HIGH,
        .pupd  = GPIO_PUPD_NONE,
        .af    = 2U,   /* AF2 = TIM4 on PD12-15 */
    };
    for (uint8_t p = 12U; p <= 15U; p++) {
        cfg.pin = p;
        gpio_init(GPIOD, &cfg);
    }
}

int main(void)
{
    rcc_init_168mhz();
    systick_init(1000U);
    led_gpio_pwm_init();

    /* TIM4: 1 kHz PWM, 1000 steps (0-999) */
    tim_pwm_init(TIM4, 83U, 999U);

    /*
     * Triangle wave fade: each channel offset by ARR/4 (250 counts)
     * so the LEDs breathe at different phases.
     */
    uint32_t t = 0U;
    uint32_t last = 0U;

    while (1) {
        uint32_t now = systick_get_tick();
        if ((now - last) >= 1U) {   /* update every 1 ms */
            last = now;
            t = (t + 1U) % 2000U;  /* 2000-step triangle period = 2 s */

            /* Triangle wave: 0→999 in first half, 999→0 in second half */
            uint32_t ch[4];
            for (uint8_t i = 0U; i < 4U; i++) {
                uint32_t phase = (t + i * 500U) % 2000U;
                ch[i] = (phase < 1000U) ? phase : (1999U - phase);
            }

            tim_pwm_set_duty(TIM4, TIM_CH1, ch[0]);
            tim_pwm_set_duty(TIM4, TIM_CH2, ch[1]);
            tim_pwm_set_duty(TIM4, TIM_CH3, ch[2]);
            tim_pwm_set_duty(TIM4, TIM_CH4, ch[3]);
        }
    }
}
