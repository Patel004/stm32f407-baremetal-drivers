#include "systick.h"
#include "rcc.h"

static volatile uint32_t g_tick;

void SysTick_Handler(void)
{
    g_tick++;
}

void systick_init(uint32_t ticks_per_second)
{
    /*
     * SysTick_Config (CMSIS) sets:
     *   SysTick->LOAD = (SystemCoreClock / ticks_per_second) - 1
     *   SysTick->VAL  = 0  (reset current value)
     *   SysTick->CTRL = ENABLE | TICKINT | CLKSOURCE (use AHB, not AHB/8)
     *
     * LOAD is a 24-bit register (max 16,777,215). At 168 MHz and 1000 Hz:
     *   LOAD = 168,000,000 / 1,000 - 1 = 167,999  ← fits in 24 bits.
     *
     * At 1 Hz: LOAD would be 167,999,999 which DOES NOT fit in 24 bits.
     * Minimum tick rate for a 168 MHz core is ceil(168e6 / 16,777,216) ≈ 11 Hz.
     */
    SysTick_Config(SystemCoreClock / ticks_per_second);

    /*
     * SysTick_IRQn = -1 (a Cortex-M core exception).
     * Set to lowest priority (15) so peripheral ISRs are never delayed
     * by the tick handler. NVIC_SetPriority handles negative IRQn values
     * by writing SCB->SHP instead of NVIC->IP.
     */
    NVIC_SetPriority(SysTick_IRQn, 15U);
    g_tick = 0U;
}

uint32_t systick_get_tick(void)
{
    return g_tick;
}

void systick_delay_ms(uint32_t ms)
{
    uint32_t start = g_tick;
    /*
     * Unsigned subtraction wraps correctly even when g_tick overflows
     * back through zero. (g_tick - start) is always the elapsed time
     * as long as the delay < 2^32 ms (~49 days at 1 kHz).
     */
    while ((g_tick - start) < ms)
        ;
}
