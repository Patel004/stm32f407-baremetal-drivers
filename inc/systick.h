#ifndef SYSTICK_H
#define SYSTICK_H

#include <stdint.h>
#include "stm32f4xx.h"

/*
 * Configure SysTick to fire at `ticks_per_second` Hz using the
 * processor clock (AHB, 168 MHz). Calls the CMSIS SysTick_Config()
 * helper which sets LOAD, clears VAL, and enables the counter and
 * the TICKINT flag.
 *
 * Sets SysTick priority to 15 (lowest Cortex-M4 priority) so that
 * time-critical peripheral ISRs are never delayed by the tick handler.
 *
 * After this call, systick_get_tick() increments at ticks_per_second Hz.
 * Common usage: systick_init(1000) for a 1 ms time base.
 */
void     systick_init(uint32_t ticks_per_second);

/* Return the current tick count (monotonically increasing). */
uint32_t systick_get_tick(void);

/*
 * Blocking delay. Uses tick subtraction which handles uint32_t wrap-around
 * correctly for delays up to ~49 days at 1 kHz tick rate.
 */
void     systick_delay_ms(uint32_t ms);

#endif /* SYSTICK_H */
