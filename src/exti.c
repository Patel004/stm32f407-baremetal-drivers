#include "exti.h"

/* Map EXTI pin number to its NVIC IRQ number.
 * Lines 0-4 each have a dedicated vector; 5-9 share EXTI9_5; 10-15 share EXTI15_10. */
static IRQn_Type exti_pin_to_irqn(uint8_t pin)
{
    if (pin <= 4U)
        return (IRQn_Type)((int)EXTI0_IRQn + pin);  /* sequential: 6,7,8,9,10 */
    else if (pin <= 9U)
        return EXTI9_5_IRQn;
    else
        return EXTI15_10_IRQn;
}

void exti_init(GPIO_TypeDef *port, uint8_t pin, EXTI_Trigger_t trigger,
               uint8_t nvic_priority)
{
    /*
     * Step 1 — Enable SYSCFG peripheral clock on APB2.
     * SYSCFG_EXTICR registers are inside the SYSCFG block; it can't be
     * written without the clock running. The read-back prevents the
     * compiler or CPU from issuing the next register access before the
     * clock gate actually opens.
     */
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    (void)RCC->APB2ENR;

    /*
     * Step 2 — Connect the GPIO port to the EXTI line via SYSCFG_EXTICR.
     * Four EXTICR registers cover 16 lines (4 lines × 4 registers).
     * Each 4-bit field holds the port index (0=GPIOA, 1=GPIOB, …).
     * The port index is derived from the port base address, consistent
     * with rcc_gpio_clk_enable().
     */
    uint32_t port_idx = ((uint32_t)port - GPIOA_BASE) / 0x400U;
    uint32_t reg_idx  = pin / 4U;         /* which EXTICR register (0-3) */
    uint32_t bit_pos  = (pin % 4U) * 4U;  /* bit offset within that register */

    SYSCFG->EXTICR[reg_idx] &= ~(0xFU << bit_pos);
    SYSCFG->EXTICR[reg_idx] |=  (port_idx << bit_pos);

    /*
     * Step 3 — Configure edge trigger.
     * RTSR and FTSR are independent; both can be set for dual-edge.
     * Clear both first, then set the requested combination.
     */
    EXTI->RTSR &= ~(1U << pin);
    EXTI->FTSR &= ~(1U << pin);

    if (trigger == EXTI_TRIGGER_RISING  || trigger == EXTI_TRIGGER_BOTH)
        EXTI->RTSR |= (1U << pin);
    if (trigger == EXTI_TRIGGER_FALLING || trigger == EXTI_TRIGGER_BOTH)
        EXTI->FTSR |= (1U << pin);

    /*
     * Step 4 — Unmask the EXTI interrupt line.
     * IMR (Interrupt Mask Register): a 0 in a bit masks (suppresses) that
     * line regardless of the trigger or NVIC state. Set it to 1 to allow
     * the pending bit to propagate to the NVIC.
     */
    EXTI->IMR |= (1U << pin);

    /*
     * Step 5 — Configure NVIC.
     * Priority must be set before enabling, otherwise the priority could
     * be wrong if an interrupt fires immediately after NVIC_EnableIRQ.
     * Lower numerical value = higher priority on Cortex-M.
     */
    IRQn_Type irqn = exti_pin_to_irqn(pin);
    NVIC_SetPriority(irqn, nvic_priority);
    NVIC_EnableIRQ(irqn);
}

void exti_clear_pending(uint8_t pin)
{
    /*
     * EXTI_PR is a write-1-to-clear register. Writing 0 has no effect.
     * This is critical — if the pending bit is not cleared before
     * returning from the ISR, the NVIC immediately re-enters the handler
     * producing an infinite interrupt storm.
     */
    EXTI->PR = (1U << pin);
}
