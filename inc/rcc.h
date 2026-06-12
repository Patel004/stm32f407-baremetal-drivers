#ifndef RCC_H
#define RCC_H

#include <stdint.h>
#include "stm32f4xx.h"

/*
 * Maintained by rcc_init_168mhz(). Matches the actual SYSCLK after PLL
 * lock. Starts at the reset default (HSI, 16 MHz) and is updated once
 * the PLL is running.
 */
extern uint32_t SystemCoreClock;

/*
 * Configure clocks for 168 MHz operation using the 8 MHz HSE crystal.
 *
 * PLL parameters (all derived from VCO_in = HSE / PLLM = 2 MHz):
 *   PLLM = 4   →  VCO input  = 8 / 4  = 2 MHz   (recommended 1-2 MHz)
 *   PLLN = 168  →  VCO output = 2 × 168 = 336 MHz (must be 100-432 MHz)
 *   PLLP = 2   →  SYSCLK     = 336 / 2 = 168 MHz
 *   PLLQ = 7   →  USB clock  = 336 / 7 = 48 MHz  (USB spec requirement)
 *
 * Bus prescalers:
 *   AHB  = SYSCLK / 1 = 168 MHz
 *   APB1 = AHB    / 4 =  42 MHz  (max 42 MHz per datasheet)
 *   APB2 = AHB    / 2 =  84 MHz  (max 84 MHz per datasheet)
 *
 * Flash latency: 5 wait states + prefetch enable (RM0090 Table 10,
 *   VDD = 2.7-3.6 V, HCLK ≤ 168 MHz → LATENCY = 5).
 */
void rcc_init_168mhz(void);

/*
 * Enable the AHB1 peripheral clock for the given GPIO port.
 * The clock enable register bit is derived from the port base address,
 * so this works for GPIOA through GPIOI without a switch statement.
 * A dummy read-back after the write ensures the clock is active before
 * the caller accesses any peripheral registers (ARM erratum: a register
 * access issued in the same bus cycle as the clock enable may be lost).
 */
void rcc_gpio_clk_enable(GPIO_TypeDef *port);

#endif /* RCC_H */
