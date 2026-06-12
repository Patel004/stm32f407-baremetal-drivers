#include <stdint.h>
#include "rcc.h"
#include "gpio.h"

/*
 * STM32F407G-DISC1 hardware connections:
 *   PA0        — User button (B1), active-high (pressed = 1), no pull needed
 *                (the board has a 10 kΩ pull-down to GND)
 *   PD12 (LD4) — Green  LED
 *   PD13 (LD3) — Orange LED
 *   PD14 (LD5) — Red    LED
 *   PD15 (LD6) — Blue   LED
 *
 * Behaviour: each button press advances a 4-bit binary counter displayed
 * on the four LEDs (PD12 = bit 0, PD15 = bit 3).  After 15 the counter
 * wraps to 0, giving 16 distinct patterns with no external interrupt needed.
 */

#define BTN_PORT   GPIOA
#define BTN_PIN    0U

#define LED_PORT   GPIOD
#define LED_PIN0   12U   /* green  */
#define LED_PIN1   13U   /* orange */
#define LED_PIN2   14U   /* red    */
#define LED_PIN3   15U   /* blue   */

/* Approximate busy-wait delay using NOP loops.
 * At 168 MHz, each iteration is ~2 cycles → ~12 ns.
 * 84000 iterations ≈ 1 ms. Not cycle-accurate; good enough for debounce. */
static void delay_ms(uint32_t ms)
{
    for (uint32_t i = 0; i < ms * 84000U; i++)
        __asm volatile("nop");
}

static void leds_write(uint8_t pattern)
{
    gpio_write_pin(LED_PORT, LED_PIN0, (pattern >> 0U) & 1U);
    gpio_write_pin(LED_PORT, LED_PIN1, (pattern >> 1U) & 1U);
    gpio_write_pin(LED_PORT, LED_PIN2, (pattern >> 2U) & 1U);
    gpio_write_pin(LED_PORT, LED_PIN3, (pattern >> 3U) & 1U);
}

int main(void)
{
    /* ---- Clock setup ------------------------------------------------ */
    rcc_init_168mhz();

    /* ---- Enable GPIO peripheral clocks ------------------------------ */
    rcc_gpio_clk_enable(GPIOA);
    rcc_gpio_clk_enable(GPIOD);

    /* ---- Button PA0: input, floating (board pull-down handles it) --- */
    GPIO_Config_t btn = {
        .pin   = BTN_PIN,
        .mode  = GPIO_MODE_INPUT,
        .otype = GPIO_OTYPE_PP,   /* irrelevant for input mode */
        .speed = GPIO_SPEED_LOW,
        .pupd  = GPIO_PUPD_NONE,
        .af    = 0U,
    };
    gpio_init(BTN_PORT, &btn);

    /* ---- LEDs PD12-15: push-pull output, low speed ------------------ */
    GPIO_Config_t led = {
        .mode  = GPIO_MODE_OUTPUT,
        .otype = GPIO_OTYPE_PP,
        .speed = GPIO_SPEED_LOW,
        .pupd  = GPIO_PUPD_NONE,
        .af    = 0U,
    };
    for (uint8_t p = LED_PIN0; p <= LED_PIN3; p++) {
        led.pin = p;
        gpio_init(LED_PORT, &led);
    }

    /* ---- Main loop --------------------------------------------------- */
    uint8_t pattern  = 0U;
    uint8_t prev_btn = 0U;

    leds_write(pattern);

    while (1) {
        uint8_t btn_state = gpio_read_pin(BTN_PORT, BTN_PIN);

        /* Rising-edge detect — only act on the transition, not the level.
         * This prevents the pattern from racing through values while the
         * button is held. */
        if (btn_state && !prev_btn) {
            delay_ms(20U);   /* software debounce: ignore glitches <20 ms */

            /* Re-sample after debounce window to confirm genuine press */
            if (gpio_read_pin(BTN_PORT, BTN_PIN)) {
                pattern = (pattern + 1U) & 0x0FU;   /* wrap at 16 */
                leds_write(pattern);
            }
        }

        prev_btn = btn_state;
    }
}
