#include <stdint.h>
#include "rcc.h"
#include "gpio.h"
#include "systick.h"

/*
 * Blink LEDs PD12-15 using SysTick as a 1 ms time base.
 * Each LED has a different blink period to verify independent timing.
 *
 *   PD12 (green)  — 250 ms on / 250 ms off  (2 Hz)
 *   PD13 (orange) — 500 ms on / 500 ms off  (1 Hz)
 *   PD14 (red)    — 750 ms period
 *   PD15 (blue)   — 1000 ms on / 1000 ms off (0.5 Hz)
 */

static void leds_init(void)
{
    rcc_gpio_clk_enable(GPIOD);
    GPIO_Config_t cfg = {
        .mode  = GPIO_MODE_OUTPUT,
        .otype = GPIO_OTYPE_PP,
        .speed = GPIO_SPEED_LOW,
        .pupd  = GPIO_PUPD_NONE,
        .af    = 0U,
    };
    for (uint8_t p = 12U; p <= 15U; p++) {
        cfg.pin = p;
        gpio_init(GPIOD, &cfg);
    }
}

int main(void)
{
    rcc_init_168mhz();
    systick_init(1000U);   /* 1 kHz → 1 ms tick */
    leds_init();

    uint32_t periods[4] = {250U, 500U, 750U, 1000U};
    uint32_t last[4]    = {0U, 0U, 0U, 0U};
    uint8_t  state[4]   = {0U, 0U, 0U, 0U};

    while (1) {
        uint32_t now = systick_get_tick();
        for (uint8_t i = 0U; i < 4U; i++) {
            if ((now - last[i]) >= periods[i]) {
                last[i] = now;
                state[i] ^= 1U;
                gpio_write_pin(GPIOD, 12U + i, state[i]);
            }
        }
    }
}
