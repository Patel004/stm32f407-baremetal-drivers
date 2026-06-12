# SysTick — Cortex-M4 System Timer

## Register Init Sequence

```
1. SysTick_Config(SystemCoreClock / ticks_per_second)
   — sets LOAD = (168,000,000 / 1000) - 1 = 167,999
   — sets VAL  = 0  (reset counter)
   — sets CTRL = ENABLE | TICKINT | CLKSOURCE (AHB, not AHB/8)
2. NVIC_SetPriority(SysTick_IRQn, 15)   // lowest priority
3. g_tick = 0                            // reset software counter
```

SysTick_Config is a CMSIS inline function; it encapsulates the above three writes.

### Why SysTick priority = 15 (lowest)?

SysTick is a periodic housekeeping timer — missing one tick by a few microseconds is inconsequential. If SysTick were at high priority (e.g., 0), it would preempt every peripheral ISR (UART receive, SPI DMA complete, EXTI button). A 1 kHz tick at priority 0 means every 1 ms the CPU is forced away from critical ISR work for ~100 cycles of SysTick handler overhead. At priority 15, SysTick waits behind all other ISRs; the maximum additional latency at 1 kHz is one tick period (1 ms), which is imperceptible.

### CLKSOURCE bit: AHB vs AHB/8

Two clock options exist for SysTick:
- `CLKSOURCE=1`: AHB (processor clock) = 168 MHz. LOAD period in AHB cycles.
- `CLKSOURCE=0`: AHB/8 = 21 MHz. LOAD period in AHB/8 cycles.

CMSIS `SysTick_Config()` sets CLKSOURCE=1 (AHB). Using AHB means LOAD = SystemCoreClock/ticks_per_second directly — no division needed. With AHB/8, LOAD = SystemCoreClock/8/ticks_per_second = 21,000 for 1 kHz, but if SystemCoreClock is not a multiple of 8, rounding error produces a slightly off-frequency tick.

### 24-bit LOAD limit

LOAD is a 24-bit register (max 16,777,215). At 168 MHz:
- Minimum tick rate: 168,000,000 / 16,777,215 ≈ 11 Hz (10 Hz is not achievable with the processor clock).
- For rates < 11 Hz, use the AHB/8 source (max period ≈ 0.8 s = 1.25 Hz minimum).

## delay_ms Design: Unsigned Subtraction Handles Overflow

```c
void systick_delay_ms(uint32_t ms)
{
    uint32_t start = g_tick;
    while ((g_tick - start) < ms)
        ;
}
```

When `g_tick` overflows from 0xFFFFFFFF to 0x00000000:
- `start = 0xFFFFFF00` (near end)
- `g_tick = 0x00000010` (just after wrap)
- `g_tick - start = 0x00000010 - 0xFFFFFF00 = 0x00000110 = 272` (correct elapsed!)

This works because unsigned 32-bit subtraction wraps modulo 2^32 — the same property that makes C ring buffers correct. The maximum delay before the subtraction itself would re-wrap is 2^32 ms ≈ 49 days, which is adequate.

## Common Bugs

1. **`g_tick` not declared `volatile`.** The compiler sees the main loop reading `g_tick` and SysTick_Handler writing it, but without `volatile` it may cache `g_tick` in a register across loop iterations. The delay loop spins forever (cached stale value never matches). `volatile uint32_t g_tick` forces a fresh memory read each iteration.

2. **Calling `systick_delay_ms` from an ISR.** `g_tick` is updated by SysTick_Handler. If `systick_delay_ms` is called from a higher-priority ISR, SysTick is preempted — `g_tick` never increments — and the function hangs forever. Never call blocking delay from an ISR; use the tick counter only for non-blocking elapsed-time checks.

3. **LOAD overflow at low tick rates.** Requesting 5 Hz at 168 MHz: LOAD = 168,000,000/5 - 1 = 33,599,999 > 16,777,215. SysTick_Config returns 1 (error) and leaves the timer at the previous LOAD value. The tick rate is silently wrong. Always check the return value of SysTick_Config.

## Common Pitfalls & Design Questions

**Q1: SysTick is inside the Cortex-M core, not a peripheral. What's the practical difference?**

Cortex-M core registers are memory-mapped in the 0xE0000000 "PPB" (Private Peripheral Bus) space, which is not gated by the RCC peripheral clock tree. SysTick always has a clock available (either the AHB clock or AHB/8 through the core). In contrast, TIM2-14 clocks are gated by RCC_APBxENR; forgetting to enable the clock means all register reads return 0. SysTick also uses the Cortex-M standard vector table position (−1 / 15), so it's available on all Cortex-M cores regardless of vendor — code that uses SysTick is portable across STM32, nRF, i.MX RT, etc. without changes.

**Q2: How do you implement a non-blocking delay (like a timeout)?**

Instead of busy-waiting, record the start tick and check elapsed time each iteration of the main loop:
```c
uint32_t start = systick_get_tick();
// ... do other work ...
if ((systick_get_tick() - start) >= timeout_ms) {
    // handle timeout
}
```
This lets the main loop remain responsive (handle UART, process packets, etc.) while tracking elapsed time. The key insight is that the subtraction check is equivalent to `delay_ms` but non-blocking.

**Q3: SysTick fires every 1 ms. The MCU runs at 168 MHz. How much overhead does this introduce?**

Each SysTick invocation: enter handler (~12 cycles push/pop stacking), increment g_tick (~2 cycles), exit handler (~12 cycles). Total ≈ 26 cycles per tick. At 1 kHz: 26,000 cycles/second out of 168,000,000 = **0.015% CPU overhead**. Raising the tick rate to 10 kHz gives 0.15% — still negligible. The tick rate choice is dominated by resolution requirements (1 ms is sufficient for most debounce, LED timing, and timeout applications), not CPU overhead.
