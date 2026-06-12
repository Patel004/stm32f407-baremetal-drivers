# STM32F407 Bare-Metal Driver Library

Register-level peripheral drivers for the STM32F407G-DISC1 discovery board — no HAL, no CubeMX, no generated code.

**✅ All examples build clean · 🔧 Hardware validation in progress**

---

## Hardware

| Item | Detail |
|------|--------|
| Board | STM32F407G-DISC1 |
| MCU | STM32F407VG — Cortex-M4F, FPU, 1 MB Flash, 192 KB RAM |
| Clock | 168 MHz SYSCLK via HSE (8 MHz crystal) + PLL |
| AHB | 168 MHz |
| APB1 | 42 MHz |
| APB2 | 84 MHz |

PLL parameters: M=4, N=168, P=2, Q=7 → VCO=336 MHz, SYSCLK=168 MHz, USB=48 MHz.
Flash latency set to 5 wait states + prefetch/I-cache/D-cache before the PLL switch — the critical ordering constraint documented in detail in [docs/rcc_gpio.md](docs/rcc_gpio.md).

---

## Drivers

| Driver | File | What it implements | Key technique |
|--------|------|--------------------|---------------|
| RCC | [src/rcc.c](src/rcc.c) | HSE + PLL clock tree, peripheral clock enable | Flash latency before clock switch; read-back after clock gate |
| GPIO | [src/gpio.c](src/gpio.c) | Pin init (mode/otype/speed/pull/AF), read, write, toggle | BSRR for atomic interrupt-safe output |
| EXTI | [src/exti.c](src/exti.c) | GPIO interrupt on any pin, edge selection, NVIC | SYSCFG_EXTICR routing; write-1-to-clear PR register |
| UART | [src/uart.c](src/uart.c) | USART1/2/3 full-duplex, 8-N-1 | Interrupt-driven RX with 128-byte power-of-2 ring buffer; SPSC lock-free design |
| SysTick | [src/systick.c](src/systick.c) | 1 ms system tick, blocking and non-blocking delay | Priority-15 handler; unsigned subtraction handles 32-bit overflow correctly |
| TIM | [src/tim.c](src/tim.c) | General-purpose timer, 4-channel PWM | EGR=UG to preload shadow registers; OC preload for glitch-free duty updates |
| SPI | [src/spi.c](src/spi.c) | Full-duplex SPI master, configurable mode and baud | SSM+SSI to avoid MODF; TXE→write→RXNE→read sequence |
| I2C | [src/i2c.c](src/i2c.c) | I2C master write/read/mem-read, Sm and Fm speed | SWRST on init to clear stuck BUSY; BTF wait before STOP; ACK cleared before last receive byte |
| ADC | [src/adc.c](src/adc.c) | ADC1 continuous scan, internal temperature and Vrefint | DMA2 circular mode; DDS=1 to keep requests active; 480-cycle sample time for temp sensor |

---

## Examples

| # | Example | Description | Flash (text) |
|---|---------|-------------|-------------|
| 01 | [gpio_button_led](examples/01_gpio_button_led/main.c) | Button PA0 (polling) cycles a 4-bit LED binary counter on PD12–15 | 1360 B |
| 02 | [exti_button_irq](examples/02_exti_button_irq/main.c) | Button via EXTI0 rising-edge interrupt; main loop sleeps with WFI | 1620 B |
| 03 | [uart_hello](examples/03_uart_hello/main.c) | USART2 (ST-LINK VCP) at 115200 — banner print + character echo | 1820 B |
| 04 | [systick_blink](examples/04_systick_blink/main.c) | SysTick 1 ms tick; four LEDs blinking at independent periods | 1408 B |
| 05 | [tim_pwm](examples/05_tim_pwm/main.c) | TIM4 PWM on PD12–15 (AF2); triangle-wave breathing at different phases | 1680 B |
| 06 | [spi_lis3dsh](examples/06_spi_lis3dsh/main.c) | SPI1 Mode 3 to LIS3DSH accelerometer; WHO_AM_I verify + XYZ read in mg | 2664 B |
| 07 | [i2c_scan](examples/07_i2c_scan/main.c) | I2C1 100 kHz bus scanner; prints address table via USART2 | 2492 B |
| 08 | [adc_dma](examples/08_adc_dma/main.c) | ADC1 continuous scan of PA1, internal temperature, Vrefint via DMA2 | 2572 B |

All sizes measured at `-Og -g3` with `--gc-sections`. The 3.5 KB BSS floor is the three UART ring buffers (3 × 128 B) plus heap/stack reservation.

---

## Build

**Toolchain:** `arm-none-eabi-gcc` 14.x with Cortex-M4F hard-float ABI.

```sh
# Build one example (produces build/<name>/firmware.{elf,bin,map})
make EXAMPLE=01_gpio_button_led

# Show section sizes
make size EXAMPLE=01_gpio_button_led

# Flash via ST-LINK (board must be connected)
make flash EXAMPLE=01_gpio_button_led

# Remove all build artefacts
make clean
```

The Makefile automatically discovers all `src/*.c` driver files, so adding a new driver requires no Makefile edits — only a new `.c` in `src/`.

**Flags used:**

```
-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
-DSTM32F407xx -Og -g3 -ffunction-sections -fdata-sections
--specs=nosys.specs --specs=nano.specs -Wl,--gc-sections
```

**Flash (manual):**

```sh
st-flash --reset write build/01_gpio_button_led/firmware.bin 0x08000000
```

---

## Repository Structure

```
stm32f407-baremetal-drivers/
├── Makefile                         — builds any example: make EXAMPLE=<name>
├── linker/
│   └── stm32f407vg.ld               — memory map: Flash 1M, SRAM1 112K, SRAM2 16K, CCM 64K
├── startup/
│   └── startup_stm32f407.s          — FPU enable, .data copy, .bss zero, full 98-vector table
├── Drivers/CMSIS/
│   ├── Core/Include/                — ARM core_cm4.h and Cortex-M4 intrinsics
│   └── Device/ST/STM32F4xx/Include/ — STM32F407 register definitions (stm32f407xx.h)
├── inc/                             — driver public headers
│   ├── rcc.h  gpio.h  exti.h  uart.h
│   └── systick.h  tim.h  spi.h  i2c.h  adc.h
├── src/                             — driver implementations
│   ├── rcc.c  gpio.c  exti.c  uart.c
│   └── systick.c  tim.c  spi.c  i2c.c  adc.c
├── examples/
│   ├── 01_gpio_button_led/main.c
│   ├── 02_exti_button_irq/main.c
│   ├── 03_uart_hello/main.c
│   ├── 04_systick_blink/main.c
│   ├── 05_tim_pwm/main.c
│   ├── 06_spi_lis3dsh/main.c
│   ├── 07_i2c_scan/main.c
│   └── 08_adc_dma/main.c
└── docs/
    ├── rcc_gpio.md   — PLL math, flash latency ordering, GPIO register map
    ├── exti.md       — SYSCFG routing, pending-bit clearing, shared-vector handling
    ├── uart.md       — BRR calculation, ring buffer SPSC design, overrun handling
    ├── systick.md    — 24-bit LOAD limits, unsigned-overflow delay pattern
    ├── tim.md        — shadow register preload, EGR=UG, centre-aligned PWM
    ├── spi.md        — SPI modes, LIS3DSH protocol, DMA upgrade path
    ├── i2c.md        — CCR/TRISE formulas, arbitration, clock stretching
    └── adc_dma.md    — ADC clock budget, DDS bit, Vrefint calibration technique
```

---

## Design Decisions

**No HAL.** Every register field is written by hand, cross-referenced to RM0090. This makes the code portable to new silicon families — change the header, keep the concepts.

**CMSIS headers only.** `stm32f407xx.h` is used for register struct definitions and bit-field macros. No `stm32f4xx_hal_*.c`, no `system_stm32f4xx.c` from CubeMX. `SystemCoreClock` is maintained manually in `rcc.c`.

**Linker-script-driven startup.** `startup_stm32f407.s` is hand-written in GNU ARM assembly with the complete 98-vector table, explicit FPU enable (CP10/CP11 bits in CPACR before any C code runs), and section-copy loops that follow the linker symbols `_sidata`/`_sdata`/`_edata`/`_sbss`/`_ebss` directly.

**Atomic GPIO via BSRR.** All output writes use the Bit Set/Reset Register — a single 32-bit store, non-interruptible on Cortex-M, requiring no critical section even when called from ISR context.

**Lock-free ring buffer for UART RX.** Single-producer (ISR writes `head`) / single-consumer (application reads `tail`) design with power-of-2 size. `head` is `volatile`; `tail` is not. Reading DR in the ISR unconditionally prevents RXNE from staying asserted when the buffer is full.

---

## Documentation

Each driver has a companion document in [`docs/`](docs/) covering:
- Complete register init sequence with ordering rationale
- Why each step must come before the next
- Common bugs and their symptoms
- Three design and pitfall questions with detailed answers

---

## Dependencies

| Component | Source | License |
|-----------|--------|---------|
| CMSIS Core | [ARM-software/CMSIS_5](https://github.com/ARM-software/CMSIS_5) | Apache 2.0 |
| STM32F4 device headers | [STMicroelectronics/cmsis_device_f4](https://github.com/STMicroelectronics/cmsis_device_f4) | Apache 2.0 |
| Toolchain | arm-none-eabi-gcc 14.x | GPL |
| Flash tool | [stlink-org/stlink](https://github.com/stlink-org/stlink) | BSD |

---

## License

This project is licensed under the MIT License — see [LICENSE](LICENSE) for details.
