#include <stdint.h>
#include "rcc.h"
#include "gpio.h"
#include "exti.h"

/*
 * STM32F407G-DISC1: B1 button on PA0 (active-high, board pull-down).
 * LEDs: PD12–PD15.
 *
 * Each button press fires EXTI0 (rising edge). The ISR sets a flag;
 * main() checks the flag and advances a 4-bit LED counter. Keeping ISRs
 * short and doing work in the main loop is good embedded practice.
 */

#define BTN_PORT  GPIOA
#define BTN_PIN   0U
#define LED_PORT  GPIOD

static volatile uint8_t g_btn_event = 0;  /* set by ISR, cleared by main */

/* ISR — runs in handler mode, priority 8 */
void EXTI0_IRQHandler(void)
{
    exti_clear_pending(BTN_PIN);   /* must be first — clears NVIC re-entry */
    g_btn_event = 1;
}

static void leds_write(uint8_t pattern)
{
    for (uint8_t i = 0; i < 4U; i++)
        gpio_write_pin(LED_PORT, 12U + i, (pattern >> i) & 1U);
}

int main(void)
{
    rcc_init_168mhz();

    rcc_gpio_clk_enable(GPIOA);
    rcc_gpio_clk_enable(GPIOD);

    /* PA0: input, floating (board pull-down present) */
    GPIO_Config_t btn = {
        .pin   = BTN_PIN,
        .mode  = GPIO_MODE_INPUT,
        .otype = GPIO_OTYPE_PP,
        .speed = GPIO_SPEED_LOW,
        .pupd  = GPIO_PUPD_NONE,
        .af    = 0U,
    };
    gpio_init(BTN_PORT, &btn);

    /* PD12-15: push-pull outputs */
    GPIO_Config_t led = {
        .mode  = GPIO_MODE_OUTPUT,
        .otype = GPIO_OTYPE_PP,
        .speed = GPIO_SPEED_LOW,
        .pupd  = GPIO_PUPD_NONE,
        .af    = 0U,
    };
    for (uint8_t p = 12U; p <= 15U; p++) {
        led.pin = p;
        gpio_init(LED_PORT, &led);
    }

    /* Configure EXTI0: PA0, rising edge, NVIC priority 8 */
    exti_init(BTN_PORT, BTN_PIN, EXTI_TRIGGER_RISING, 8U);

    uint8_t pattern = 0U;
    leds_write(pattern);

    while (1) {
        if (g_btn_event) {
            g_btn_event = 0;           /* acknowledge before acting */
            pattern = (pattern + 1U) & 0x0FU;
            leds_write(pattern);
        }
        /* CPU sleeps until the next interrupt — saves power and is
         * cleaner than a busy-wait loop. WFI exits on any enabled IRQ. */
        __WFI();
    }
}
