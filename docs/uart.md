# UART — Universal Asynchronous Receiver-Transmitter

## Register Init Sequence (OVER8=0, 8-N-1)

```
1. RCC->APBxENR |= USARTx_EN           // enable peripheral clock
2. (void)RCC->APBxENR                  // read-back: gate must open
3. Configure TX/RX GPIO as AF7 (done externally by caller)
4. uart->BRR = (fPCLK + baud/2) / baud // set baud rate divisor
5. uart->CR1 = UE | TE | RE | RXNEIE  // enable USART, TX, RX, RX interrupt
6. NVIC_SetPriority + NVIC_EnableIRQ   // arm the NVIC channel
```

### Why each step is in this order

**Step 1-2**: Same gate-open pattern as all peripherals. USART registers read 0 with the clock off; writing BRR or CR1 before the clock is on is silently ignored.

**Step 3 (GPIO before USART enable)**: The TX pin must be in AF mode before UE is set. If the pin is still in default input mode when TE becomes active, the USART drives the TX line through an HiZ pin — the line floats and the receiver sees garbage.

**Step 4 (BRR before CR1)**: RM0090 §30.6.4 note: "USART baud rate register (BRR) must be set when UE = 0." Some STM32 generations latch BRR at enable time; writing BRR after UE is set produces undefined baud rate behaviour. Configure BRR first, always.

**Step 5 (UE | TE | RE | RXNEIE in one write)**: Enables the USART, both directions, and the RXNE interrupt atomically. The RXNEIE enables the ISR path; without it, received bytes fill the internal shift register and overrun without notice.

## BRR Calculation

With 16× oversampling (OVER8=0):

```
USARTDIV = fPCLK / baud
BRR[15:4] = floor(USARTDIV)          ← mantissa
BRR[3:0]  = round(frac(USARTDIV)×16) ← fraction
```

Simplification: `BRR = (fPCLK + baud/2) / baud` (integer arithmetic, rounds to nearest).

**Example** (USART2, fPCLK=42 MHz, baud=115200):
```
BRR = (42,000,000 + 57,600) / 115,200 = 365
actual_baud = 42,000,000 / 365 = 115,068 Hz  (−0.11%, within ±2% tolerance)
```

## Ring Buffer Design (SPSC — Single Producer, Single Consumer)

```
          ISR (producer)               App (consumer)
          writes: head                  reads: tail
          reads:  tail (only to check full)
```

- `head` is `volatile` — modified by ISR, read by application.
- `tail` is not `volatile` — only the application (main loop) reads/writes it.
- Power-of-2 buffer size allows `& (SIZE-1)` instead of `% SIZE` (one instruction vs division).
- Reading DR in the ISR **unconditionally** (even when the buffer is full) clears RXNE. This prevents an interrupt storm where RXNE stays asserted because DR was never read.

## Common Bugs

1. **Setting BRR after UE.** Result: garbage baud rate, receiver sees nothing. Always configure BRR while UE=0.

2. **Wrong fPCLK used for BRR.** USART1/6 are on APB2 (84 MHz), USART2/3 are on APB1 (42 MHz). Using the wrong clock produces baud rate off by 2×. Common when copy-pasting from an USART2 config to USART1.

3. **TX pin not in AF mode.** USART drives TXD through the AF path, not ODR. If MODER is still input (00) or output (01), the TX line floats and the frame is never transmitted.

4. **Polling uart->SR for RXNE in main while RXNEIE is enabled.** If both the ISR and main read DR, one of them consumes the byte and the other gets a stale/zero read. Pick one path: either all IRQ-driven (ring buffer) or all polling (no ISR).

5. **Not clearing TC before the first byte in DMA TX mode.** If using DMA for TX, TC (Transfer Complete) must be cleared before enabling DMA TX, otherwise the first DMA completion fires an immediate interrupt.

## Common Pitfalls & Design Questions

**Q1: The STM32 BRR has a fractional field. Why not just use an integer divisor?**

A fractional baud rate generator allows the USART to hit any standard baud rate with low error even when the peripheral clock is not an exact multiple of the target baud rate. With a 4-bit fraction, the actual divisor is `mantissa + fraction/16`, giving 16 sub-integer steps. Without the fraction, 42 MHz / 115200 ≈ 364.6 would truncate to 364 and produce 42e6/364 = 115,385 Hz (a 0.16% error going the other direction). With the fraction, BRR=365 gives 115,068 Hz (0.11% error). The difference seems small, but at 115200 baud one bit is ~8.7 µs; a 0.3% clock error over a 10-bit frame (start+8+stop) accumulates to 0.03 bits — safely within the ±2% UART tolerance.

**Q2: Why does the ring buffer use `volatile uint16_t head` but not `volatile uint16_t tail`?**

`head` is written by the ISR (producer) and read by the application (consumer). Without `volatile`, the compiler may cache `head` in a register across loop iterations, causing the application to never observe updates. `tail` is only ever read or written by the application (the ISR only reads `tail` to check if the buffer is full, and that read is a snapshot that's fine to be slightly stale — a full buffer just drops the byte). Marking `tail` volatile would add unnecessary memory fence overhead on every iteration of the consumer loop.

**Q3: What happens if the ring buffer overruns? How would you improve it?**

The current implementation silently drops the incoming byte by still reading DR (clearing RXNE) but not advancing `head`. This prevents interrupt storms but causes data loss. Improvements: (1) increment an `overrun_count` statistic the application can query; (2) use DMA in circular mode (hardware reads DR into memory automatically, with a half-transfer interrupt for double-buffering); (3) for UART protocols with flow control (RTS/CTS), assert RTS high when the buffer reaches a high-water mark to pause the sender.
