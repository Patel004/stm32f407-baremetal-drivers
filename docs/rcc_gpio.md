# RCC + GPIO — Clock Tree and I/O Driver

## RCC Init Sequence (`rcc_init_168mhz`)

```
1.  RCC->CR |= HSEON                       // power up HSE oscillator
2.  while (!(RCC->CR & HSERDY))            // wait for HSE to stabilise
3.  FLASH->ACR = LATENCY_5WS | PRFTEN | ICEN | DCEN  // set flash wait states FIRST
4.  while ((FLASH->ACR & LATENCY) != 5WS) // confirm latency is accepted
5.  RCC->PLLCFGR = PLLSRC_HSE | M=4 | N=168 | P=0 | Q=7  // configure PLL
6.  RCC->CR |= PLLON                       // enable PLL
7.  while (!(RCC->CR & PLLRDY))           // wait for PLL lock
8.  RCC->CFGR = HPRE_DIV1 | PPRE1_DIV4 | PPRE2_DIV2  // set bus prescalers
9.  RCC->CFGR |= SW_PLL                   // switch SYSCLK source to PLL
10. while (SWS != SWS_PLL)                // confirm switch is complete
11. SystemCoreClock = 168,000,000         // update software variable
```

### Why each step is in this order

**Step 3 (Flash latency before PLL switch)**: This is the most critical ordering constraint in all of embedded STM32 programming. The Flash array's read timing is fixed in silicon at approximately 30 ns. At 168 MHz the CPU requests a new fetch every 5.95 ns — faster than the array can respond. The controller inserts wait states (stall cycles) to slow the bus. If the clock is switched first and latency set second, there is a brief window where the CPU runs at 168 MHz with 0 wait states, and instruction fetches return garbage. This is a silent failure — no fault, just wrong values in registers, wrong branch targets, random behaviour.

**Step 8 (Bus prescalers before clock switch)**: APB1 is rated for 42 MHz maximum. If SYSCLK switches to 168 MHz before PPRE1=÷4 is written, APB1 briefly runs at 168 MHz, exceeding the peripheral ratings. The prescalers must be in place before the fast clock reaches the bus.

**Step 9-10 (Poll SWS before proceeding)**: Writing SW[1:0]=10 starts the mux transition, but the hardware takes a few cycles to switch. Reading SWS confirms the switch completed; subsequent code then runs with the new stable clock.

## PLL Math

```
HSE = 8 MHz
VCO_in  = HSE / PLLM   = 8 / 4        =   2 MHz   (recommended 1-2 MHz)
VCO_out = VCO_in × PLLN = 2 × 168     = 336 MHz   (must be 100-432 MHz)
SYSCLK  = VCO_out / PLLP = 336 / 2    = 168 MHz
USB_CLK = VCO_out / PLLQ = 336 / 7    =  48 MHz   (USB spec requirement)
```

PLLP encoding: 00=÷2, 01=÷4, 10=÷6, 11=÷8. To get ÷2, write 0b00.

## Flash Wait States

| HCLK (3.3V) | Wait states |
|-------------|-------------|
| ≤ 30 MHz    | 0 WS        |
| ≤ 60 MHz    | 1 WS        |
| ≤ 90 MHz    | 2 WS        |
| ≤ 120 MHz   | 3 WS        |
| ≤ 150 MHz   | 4 WS        |
| ≤ 168 MHz   | 5 WS        |

**Prefetch + I/D cache**: With 5 WS the raw flash is slow, but the 64-line instruction cache and 8-line data cache (D-cache) absorb most of the latency for loops and data-hot code. Enabling them is always correct for the STM32F407.

## GPIO Register Map

| Register | Bits/pin | Function                          |
|----------|----------|-----------------------------------|
| MODER    | 2        | 00=Input, 01=Output, 10=AF, 11=Analog |
| OTYPER   | 1        | 0=Push-pull, 1=Open-drain         |
| OSPEEDR  | 2        | 00=Low, 01=Med, 10=High, 11=VHigh |
| PUPDR    | 2        | 00=None, 01=PU, 10=PD             |
| IDR      | 1        | Read-only input value             |
| ODR      | 1        | Output data (read-modify-write)   |
| BSRR     | 2×16     | [15:0]=Set, [31:16]=Reset (atomic)|
| AFR[0/1] | 4        | Alternate function 0-15           |

## Common Bugs

1. **Accessing a GPIO pin before enabling its clock.** The peripheral bus is gated; the register reads back 0 and writes have no effect. Always call `rcc_gpio_clk_enable()` first.

2. **Setting flash latency after switching to PLL.** Silent data corruption during the clock transition. Set latency before switching.

3. **Not polling HSERDY / PLLRDY.** If code proceeds before the oscillator/PLL is locked, BRR and CCR calculations based on the assumed frequency are wrong, and flash wait states may be insufficient.

4. **Using ODR ^= for GPIO toggle.** Non-atomic read-modify-write. An interrupt between the read and write can change ODR and the write-back clobbers it. Use BSRR instead.

## Common Pitfalls & Design Questions

**Q1: Why is BSRR the preferred register for GPIO output, not ODR?**

ODR requires a read-modify-write sequence (`ODR |= (1<<n)` or `ODR &= ~(1<<n)`). If an interrupt fires between the read and the write, and the ISR also writes ODR, the main-code write-back silently overwrites the ISR's change. BSRR is write-only and operates in a single 32-bit store — setting bit n in BSRR[15:0] atomically sets the output; writing to BSRR[n+16] atomically resets it. No read, no race, no critical section needed.

**Q2: The STM32 GPIO has OSPEEDR (slew rate). Why not always use VeryHigh?**

Higher slew rate means faster rising/falling edges. Faster edges mean higher-frequency harmonic content in the signal, which radiates more electromagnetic interference (EMI). For LEDs or slow signals (1-10 kHz) there is no timing benefit and it worsens EMI. For high-frequency signals (SPI clock, SDIO) you need a fast slew rate to meet setup/hold timing. The rule: use the slowest speed that still meets your timing budget.

**Q3: What is the AF (alternate function) multiplexer and why does it exist?**

The STM32F407 has far more peripheral functions than physical GPIO pins. Each pin can be connected to one of 16 different peripheral signal paths (AF0-AF15) via a multiplexer, plus its default GPIO function. AF7 on PA2 carries USART2_TX; AF5 on PA2 carries SPI1_SCK; AF1 on PA2 carries TIM2_CH3. The multiplexer is configured in AFR[0] (pins 0-7) and AFR[1] (pins 8-15) with 4 bits per pin. Without setting the correct AFR value, writing MODER=AF (0b10) connects the pin to AF0 by default, not the desired peripheral.
