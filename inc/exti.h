#ifndef EXTI_H
#define EXTI_H

#include <stdint.h>
#include "stm32f4xx.h"

typedef enum {
    EXTI_TRIGGER_RISING  = 0,   /* RTSR bit set, FTSR bit cleared */
    EXTI_TRIGGER_FALLING = 1,   /* FTSR bit set, RTSR bit cleared */
    EXTI_TRIGGER_BOTH    = 2,   /* Both RTSR and FTSR bits set    */
} EXTI_Trigger_t;

/*
 * Configure EXTI interrupt for a GPIO pin.
 *
 * Sequence:
 *   1. Enable SYSCFG clock (APB2) — SYSCFG is needed to route the GPIO
 *      port to the EXTI multiplexer.
 *   2. Write the port index into SYSCFG_EXTICR so the chosen GPIO port
 *      drives this EXTI line.
 *   3. Set the edge trigger in EXTI_RTSR / EXTI_FTSR.
 *   4. Unmask the interrupt line in EXTI_IMR.
 *   5. Set NVIC priority and enable the NVIC channel.
 *
 * Parameters:
 *   port          — GPIO port (GPIOA … GPIOI)
 *   pin           — pin number 0–15
 *   trigger       — rising, falling, or both edges
 *   nvic_priority — 0 (highest) … 15 (lowest)
 */
void exti_init(GPIO_TypeDef *port, uint8_t pin, EXTI_Trigger_t trigger,
               uint8_t nvic_priority);

/*
 * Clear the pending flag for an EXTI line.
 * MUST be called at the start of every EXTI ISR; the NVIC keeps
 * re-entering the handler until the pending bit is cleared.
 * Write 1 to EXTI_PR[pin] to clear (writing 0 has no effect).
 */
void exti_clear_pending(uint8_t pin);

#endif /* EXTI_H */
