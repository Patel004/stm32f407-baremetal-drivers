# ADC + DMA — Analog-to-Digital Converter with Direct Memory Access

## Register Init Sequence

```
ADC setup:
1.  RCC->APB2ENR |= ADC1EN                      // ADC1 clock
2.  RCC->AHB1ENR |= DMA2EN                      // DMA2 clock + read-backs
3.  ADC123_COMMON->CCR = ADCPRE_DIV4 | TSVREFE  // ADC clock ÷4, enable temp+vref
4.  ADC1->CR1 = SCAN                             // scan all channels in sequence
5.  ADC1->CR2 = CONT | DMA | DDS                // continuous, DMA, keep DMA enabled
6.  ADC1->SQRx = {channel sequence}             // build conversion sequence
7.  ADC1->SMPR1/2 = {sample times}              // 480 cycles for temp/vref
DMA setup:
8.  DMA2_Stream0->CR = 0                         // disable before config
9.  DMA2_Stream0->PAR  = &ADC1->DR              // source: ADC data register
10. DMA2_Stream0->M0AR = buf                     // destination: app buffer
11. DMA2_Stream0->NDTR = num_channels           // transfers per DMA cycle
12. DMA2_Stream0->CR = CH0 | MSIZE16 | PSIZE16 | MINC | CIRC | EN
ADC start:
13. ADC1->CR2 |= ADON                            // power up ADC (stabilise)
14. [small delay ~100 cycles]                    // t_STAB ≥ 3 µs
15. ADC1->CR2 |= SWSTART                         // trigger first conversion
```

### Why each step is in this order

**Step 3 (ADC clock before ADON)**: The ADC clock prescaler (ADCPRE in CCR) must be configured before ADON=1. Once the ADC is powered on, it uses the prescaler immediately to run its internal successive-approximation logic. Using ÷2 (42 MHz) would exceed the 36 MHz maximum, potentially causing conversion errors that appear as offset or noise — no error flag.

**Step 3 (TSVREFE before ADON)**: Internal temperature sensor and Vrefint require their bias current to be enabled before they can be sampled. TSVREFE=1 powers them on; if TSVREFE=0 when IN16 or IN17 is in the sequence, the conversion returns a spurious value (usually close to Vrefint or 0).

**Step 5 (DDS = DMA Disable Selection)**: With DDS=0, the DMA engine disables itself after completing the first full sequence (NDTR reaches 0). The ADC continues converting but DMA stops writing to the buffer — values go stale after the first pass. DDS=1 keeps DMA requests active indefinitely, enabling circular operation.

**Step 8 (disable DMA stream before config)**: Writing PAR, M0AR, NDTR, or CR while the stream is enabled is undefined behaviour per RM0090 §10.3.17. The write may be ignored or may corrupt an ongoing transfer. Always write EN=0, wait for it to clear, then configure.

**Step 13-15 (ADON, delay, SWSTART)**: RM0090 §13.3.1 requires a stabilisation time (t_STAB, typ 3 µs) after ADON before the first conversion. The small loop provides this. In continuous mode, only the first conversion needs SWSTART; the ADC restarts automatically.

## ADC Clock Budget

```
ADC clock = APB2 / ADCPRE = 84 MHz / 4 = 21 MHz
ADC max clock (VDD 2.4-3.6 V): 36 MHz
Safety margin: 21/36 = 58% of max — good margin
```

## Conversion Time

```
t_conv = (sample_time + 12) / f_ADC   [12 = successive approximation cycles]

External channels (56-cycle sample time):
  t_conv = (56 + 12) / 21 MHz = 3.24 µs

Temperature sensor (480-cycle sample time, required ≥10 µs):
  t_conv = (480 + 12) / 21 MHz = 23.4 µs  ✓ (≥10 µs)
```

## DMA Circular Mode

```
DMA2 Stream0 Channel0 → ADC1 (fixed mapping in RM0090 Table 20)
NDTR = n     — decrements each transfer; wraps to n when 0 (CIRC=1)
M0AR → buf   — pointer auto-increments (MINC=1) by MSIZE after each write
PAR  → ADC_DR — stays fixed (PINC=0); ADC_DR always at same address
CIRC = 1     — DMA restarts at M0AR after NDTR transfers (circular buffer)
```

The CPU never reads ADC_DR directly. The DMA transfers each result to `buf[i]` as soon as the ADC asserts the DMA request (end of conversion). Main loop reads `buf[i]` at any time.

## Temperature Conversion Formula

From STM32F407 datasheet §5.3.21 (typical values):
```
T (°C) = (V25 - VSENSE) / Avg_Slope + 25
V25       = 0.76 V = 760 mV
Avg_Slope = 2.5 mV/°C
VSENSE (mV) = raw × VDDA / 4095 ≈ raw × 3300 / 4095

Integer form (×10 for one decimal place):
  T×10 = ((760 - VSENSE) × 10) / 25 + 250
```

Note: the STM32F407 does not have factory temperature calibration constants in flash (unlike STM32L4). The ±5°C accuracy of the internal sensor at nominal slope is sufficient for "ambient temperature" estimation but not precision measurement.

## Common Bugs

1. **ADC clock > 36 MHz.** Using ADCPRE_DIV2 with APB2=84 MHz gives 42 MHz — out of spec. Conversion results show systematic offset or noise. No error flag; the ADC appears to "work" but all readings are slightly wrong.

2. **DDS=0 in CR2.** After the first complete DMA sequence, the DMA stops accepting requests. The ADC continues triggering but results are dropped. The buffer contents freeze at the first pass. Symptom: buf[] updates once then never changes.

3. **DMA2 Stream0 CR configured while EN=1.** CR writes are ignored if EN=1. The stream runs with the previous (wrong) configuration. Always disable, wait for DMEIF/TEIF to clear, then configure.

4. **Sample time too short for temperature sensor.** The internal temp sensor is a resistive element with non-negligible source impedance. The input capacitor must fully charge before sampling; at 21 MHz, the minimum 10 µs requires at least 210 cycles. Using the default short sample time (3 or 15 cycles) causes the sampling capacitor to partially charge, reading a value that is too low (appears as sub-zero temperature).

5. **TSVREFE=0 when reading IN16/IN17.** The bias generator for the temperature sensor and Vrefint is off; the channel floats, producing random results (often 0 or 4095 depending on previous state of the sample-and-hold capacitor).

## Common Pitfalls & Design Questions

**Q1: What is DMA and why is it better than polling ADC_DR in a loop?**

DMA (Direct Memory Access) is a bus master co-processor that transfers data between peripherals and memory without CPU involvement. The ADC asserts a DMA request at end of conversion; DMA writes the 16-bit result to `buf[i]` and increments the pointer. The CPU can be executing algorithm code, handling an RTOS tick, or sleeping (WFI). Polling would require the CPU to spin on RXNE, wasting cycles at 21 MHz per sample. For 3 channels: CPU-polling burns ~70 µs of CPU time per scan; DMA burns 0 cycles per scan (except the occasional buf[] read).

**Q2: The DMA NDTR register decrements to 0 and wraps. Is there a race condition when reading buf[] from the main loop?**

Yes, and it's a known limitation of this design. The CPU reads `buf[i]` while DMA is potentially writing `buf[i]` for the next cycle. On Cortex-M4 the 16-bit read and write are both single-cycle bus operations; there is no torn read at the hardware level. The risk is reading a value from the end of one scan mixed with a value from the start of the next. For slowly-changing signals (temperature, slow analog) this is acceptable. For coherent multi-channel snapshots (e.g., 3-phase voltage), use DMA half-transfer and transfer-complete interrupts with a double buffer: the CPU processes the stable half while DMA fills the other.

**Q3: How would you improve precision — the internal Vrefint reading appears to drift?**

The ADC full-scale reference is tied to VDD, which varies with load current on the board. Reading Vrefint (whose actual voltage is factory-trimmed to 1.21 V ±10 mV) and comparing to the ADC reading gives the actual VDD: `VDD_actual = 1210 × 4095 / raw_vrefint`. Using this computed VDD instead of the nominal 3.3V in the `adc_to_mv` formula corrects for supply rail variation. On boards without a stable external reference, this technique can improve absolute accuracy from ±5% to ±0.5%.
