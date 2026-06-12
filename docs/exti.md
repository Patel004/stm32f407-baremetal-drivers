# EXTI — External Interrupt / Event Controller

## Register Init Sequence

```
1. RCC->APB2ENR |= SYSCFGEN              // enable SYSCFG peripheral clock
2. (void)RCC->APB2ENR                    // read-back: gate must open before write
3. SYSCFG->EXTICR[pin/4] = port_index    // route GPIO port to EXTI line
4. EXTI->RTSR |= (1 << pin)              // rising edge (and/or FTSR for falling)
5. EXTI->IMR  |= (1 << pin)              // unmask: allow pending→NVIC propagation
6. NVIC_SetPriority(irqn, priority)      // set before enable to avoid race
7. NVIC_EnableIRQ(irqn)                  // tell NVIC to accept this line
```

### Why each step is in this order

**Step 1-2 before Step 3**: SYSCFG registers live behind an APB clock gate. Writing EXTICR with the clock off silently does nothing — the write is lost. The read-back after enabling the clock ensures the gate is open before the first peripheral access.

**Step 3 before Step 4**: There is no strict hardware requirement for this order, but it is good practice to route the source before arming the trigger. This prevents a brief window where a spurious edge on a previously-connected port could fire.

**Step 4 before Step 5 (IMR)**: The trigger selection and IMR gate are independent. However, setting the trigger first and then unmasking in IMR means the line is never armed with the wrong trigger. If you unmask first and then configure the trigger, any glitch during configuration could fire with no trigger selected (the edge detector output would be undefined).

**Step 6 before Step 7 (NVIC priority before enable)**: NVIC_EnableIRQ immediately makes the channel eligible to receive the pending bit. If priority were set after enable, a pending interrupt could latch at the wrong (reset-default) priority level before NVIC_SetPriority executes.

## In the ISR: why clear the pending bit first

```c
void EXTI0_IRQHandler(void)
{
    exti_clear_pending(0);   // ← MUST be first
    // ... application logic ...
}
```

`EXTI->PR` is a write-1-to-clear register. The Cortex-M NVIC keeps a 1-bit pending flag per exception. When `EXTI_PR[n]` is set, the NVIC pending bit is driven high. If you do application work first and clear PR at the end, the NVIC sees the pending signal asserted the entire time and immediately re-queues the interrupt when the ISR returns — producing an infinite loop. Clearing PR first de-asserts the signal before the ISR tail-chains back to the exception return path.

## Common Bugs

1. **Forgetting to clear EXTI_PR in the ISR.** Symptom: the handler runs once, then the processor locks up consuming 100% CPU in the Default_Handler or re-entering the ISR forever.

2. **Forgetting to enable SYSCFG clock.** Symptom: EXTICR write is lost, EXTI fires on the wrong GPIO port (whatever the reset default is, usually GPIOA regardless of intent).

3. **Shared IRQ vectors (EXTI9_5, EXTI15_10) without checking PR.** When multiple pins share a vector (e.g., PA7 and PB9 both use EXTI9_5_IRQHandler), you must read EXTI_PR inside the handler to determine which line fired. Clearing the wrong bit (or all bits) causes missed events.

4. **Bounce without debounce.** Mechanical buttons produce multiple edges in ≤20 ms. Use a software timer (SysTick) or EXTI_TRIGGER_RISING + a flag that blocks re-arm for 20 ms.

5. **Floating input without pull resistor.** With no pull-up/down and no signal connected, EXTI fires continuously from noise. Always configure PUPDR or ensure external pull resistors.

## Common Pitfalls & Design Questions

**Q1: The EXTI_PR register is write-1-to-clear. Why not write-0-to-clear?**

Write-1-to-clear (W1C) allows atomic clearing of a single bit with a single store instruction — no read-modify-write needed. If it were write-0-to-clear, clearing bit 3 would require reading the register, clearing bit 3, and writing back. During that window, if the ISR runs on another core (or if an NMI fires), a pending bit set between the read and the write would be accidentally cleared in the write-back. W1C eliminates that race: you write exactly `1U << n` and only bit n is cleared.

**Q2: Why does EXTI have separate RTSR and FTSR instead of a single "trigger" field?**

Because both can be set simultaneously (EXTI_TRIGGER_BOTH) for dual-edge detection. A single field with three values (rising/falling/both) would need two bits anyway. The split register design makes setting, clearing, and reading each edge independently obvious and avoids read-modify-write overhead when only one edge is configured.

**Q3: EXTI lines 5-9 share one IRQ vector. How do you handle multiple pins correctly?**

Read `EXTI->PR` inside `EXTI9_5_IRQHandler` to find which lines are pending:
```c
void EXTI9_5_IRQHandler(void)
{
    uint32_t pending = EXTI->PR & 0x3E0U;   // mask lines 5-9
    EXTI->PR = pending;                      // clear all pending at once (W1C)
    if (pending & (1U << 5)) { /* PA5 handler */ }
    if (pending & (1U << 7)) { /* PA7 handler */ }
}
```
Clearing all pending bits in one write (instead of a loop of single-bit clears) is faster and prevents a new edge on one line from being cleared by the clear for another line.
