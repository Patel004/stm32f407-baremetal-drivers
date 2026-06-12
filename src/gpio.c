#include "gpio.h"

void gpio_init(GPIO_TypeDef *port, const GPIO_Config_t *cfg)
{
    uint32_t pin = cfg->pin;

    /*
     * MODER — 2 bits per pin, controls direction / function.
     * Clear the two bits first, then OR in the new value. This
     * read-modify-write pattern is used for all multi-bit fields.
     */
    port->MODER &= ~(3U  << (pin * 2U));
    port->MODER |=  ((uint32_t)cfg->mode  << (pin * 2U));

    /*
     * OTYPER — 1 bit per pin.
     * Open-drain is typically chosen for I2C or when wired-ORing signals.
     * For GPIO output and SPI, push-pull is the correct choice.
     */
    port->OTYPER &= ~(1U  << pin);
    port->OTYPER |=  ((uint32_t)cfg->otype << pin);

    /*
     * OSPEEDR — 2 bits per pin, slew rate.
     * Higher speed = faster edges = more EMI. Use the minimum speed
     * that meets timing requirements. For LEDs/buttons, LOW is fine.
     */
    port->OSPEEDR &= ~(3U  << (pin * 2U));
    port->OSPEEDR |=  ((uint32_t)cfg->speed << (pin * 2U));

    /*
     * PUPDR — 2 bits per pin, internal pull resistor selection.
     * Value 0b11 is reserved; the enum prevents it from being passed.
     */
    port->PUPDR &= ~(3U  << (pin * 2U));
    port->PUPDR |=  ((uint32_t)cfg->pupd  << (pin * 2U));

    /*
     * AFR — alternate function register, 4 bits per pin.
     * The register is split: AFR[0] covers pins 0–7, AFR[1] covers 8–15.
     * bit_index = (pin % 8) * 4   positions the 4-bit field within the word.
     */
    if (cfg->mode == GPIO_MODE_AF) {
        uint32_t reg_idx = pin >> 3U;             /* 0 for pins 0-7, 1 for 8-15 */
        uint32_t bit_pos = (pin & 7U) * 4U;       /* 4 bits per pin slot         */
        port->AFR[reg_idx] &= ~(0xFU << bit_pos);
        port->AFR[reg_idx] |=  ((uint32_t)cfg->af << bit_pos);
    }
}

uint8_t gpio_read_pin(GPIO_TypeDef *port, uint8_t pin)
{
    return (uint8_t)((port->IDR >> pin) & 1U);
}

void gpio_write_pin(GPIO_TypeDef *port, uint8_t pin, uint8_t val)
{
    /*
     * BSRR is a write-only, shadow-less register designed for atomic
     * bit manipulation.  A single 32-bit store is non-interruptible on
     * Cortex-M, so no critical section is needed around this call.
     *
     *   val != 0 → write 1 to BSRR[pin]      (set)
     *   val == 0 → write 1 to BSRR[pin + 16] (reset)
     */
    if (val)
        port->BSRR = (1U << pin);
    else
        port->BSRR = (1U << (pin + 16U));
}

void gpio_toggle_pin(GPIO_TypeDef *port, uint8_t pin)
{
    /*
     * Read the current output data register to determine present state,
     * then use BSRR for the actual write (not XOR on ODR, which would be
     * a non-atomic read-modify-write).
     */
    if (port->ODR & (1U << pin))
        port->BSRR = (1U << (pin + 16U));  /* currently high — reset */
    else
        port->BSRR = (1U << pin);           /* currently low  — set   */
}
