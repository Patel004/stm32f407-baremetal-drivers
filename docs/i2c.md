# I2C — Inter-Integrated Circuit

## Register Init Sequence

```
1. RCC->APB1ENR |= I2CxEN + read-back    // enable clock
2. i2c->CR1 &= ~PE                        // disable (PE=0) before config
3. i2c->CR1 |= SWRST; CR1 &= ~SWRST      // software reset to clear stuck state
4. i2c->CR2  = FREQ (APB1 in MHz = 42)   // tell I2C its input clock
5. i2c->CCR  = computed_value            // SCL frequency (Sm or Fm)
6. i2c->TRISE = computed_value           // max SCL rise time
7. i2c->CR1 |= PE                        // enable
```

### Why each step is in this order

**Step 2 (PE=0 before config)**: RM0090 §27.6.1: FREQ, CCR, and TRISE must be configured while the peripheral is disabled. Writing them with PE=1 produces undefined SCL timing.

**Step 3 (SWRST)**: The I2C state machine can be left in a stuck state if the MCU resets mid-transaction (e.g., during debugging). The BUSY flag remains set, START condition generation is blocked, and the bus appears occupied forever. A software reset via SWRST clears all internal state, including BUSY, without needing to power-cycle the device.

**Step 4 (FREQ before CCR/TRISE)**: The I2C block uses FREQ to compute internal timing tolerances. FREQ must be set to the correct APB1 clock in MHz (42 for our config) before CCR and TRISE are computed — the hardware uses FREQ to validate internal clock timing.

**Step 5 (CCR): SCL period calculation**
- Standard mode: `CCR = fAPB1 / (2 × speed) = 42,000,000 / 200,000 = 210`
  - t_high = t_low = 210 × (1/42 MHz) = 5 µs → period = 10 µs = 100 kHz
- Fast mode: `CCR = fAPB1 / (3 × speed)` with DUTY=0 (2:1 low:high ratio)

**Step 6 (TRISE)**: Limits how many APB1 clocks the state machine waits for SCL to rise before declaring a bus error. For Sm: `TRISE = fAPB1_MHz × 1000 ns / 1000 + 1 = 43`. Open-drain lines pull up slowly through external resistors; TRISE must be large enough for the pull resistor + line capacitance to charge.

## NACK Recovery

When a slave does not acknowledge an address or data byte it drives SDA high during the ACK slot, setting the AF (Acknowledge Failure) bit in SR1.

This driver uses a `wait_or_nack()` helper for all flag waits that can see a NACK (ADDR, TXE, BTF). The helper:
1. Polls `SR1` for the expected flag **or** `I2C_SR1_AF`.
2. On AF: clears it by writing zero to that bit in SR1 (AF is a write-zero-to-clear field), then issues a STOP condition.
3. On timeout: issues STOP.
4. Returns -1 in both error cases so the caller propagates the failure.

Every error path leaves SDA and SCL in the idle (high) state. The `start()` and RXNE-based waits (`wait_flag`) also issue STOP on timeout via the updated signature `wait_flag(i2c, reg, flag)`.

## I2C Transaction Flow

### Master Write
```
START → send (addr<<1 | 0) → [ACK or NACK→-1] → send byte → [ACK or NACK→-1] → ... → BTF → STOP
```
Read SR1 after ADDR to clear the ADDR flag (must read SR2 too).

### Master Read (N≥3)
```
START → send (addr<<1 | 1) → [ACK] → for bytes: read RXNE → last byte: clear ACK + STOP
```
Clearing ACK before the last byte tells the slave to stop driving after that byte.
Issuing STOP before reading the last RXNE byte is the correct sequence per RM0090 §27.3.3.

**Limitation — N=1 and N=2:** The read loop in this driver is correct for N≥3. For N=1 and N=2, RM0090 §27.3.3 requires special ordering: N=1 requires clearing ACK and setting STOP before the ADDR flag is cleared; N=2 requires setting the POS bit before the START condition. These cases must be implemented as separate branches and validated on hardware against the RM0090 flowcharts.

### Why clear ACK before reading the last byte?

The I2C master signals "I've received the last byte" by sending a NACK (no acknowledgement) after that byte. The Cortex-M4's I2C peripheral generates the ACK/NACK based on the `ACK` bit in CR1 **at the time it samples the 8th data bit**. If you clear ACK after reading the last byte from RXNE, you're already too late — the hardware has sent ACK for that byte and the slave will clock out another. The ACK must be cleared before the 8th bit of the last byte is received.

## CCR and TRISE Values

| Mode | CCR (fAPB1=42 MHz) | TRISE |
|------|-------------------|-------|
| Sm 100 kHz | 210 | 43 |
| Fm 400 kHz (DUTY=0) | 35 | 14 |

## Common Bugs

1. **Not reading SR2 after SR1 to clear ADDR.** ADDR flag clears by reading SR1 then SR2 in sequence. Reading only SR1 leaves ADDR set; the next byte write to DR is never clocked out because the state machine is stuck waiting for ADDR to clear.

2. **Bus stuck BUSY after firmware reset.** Caused by a reset mid-transaction. Fix with SWRST, or in production code also toggle SCL manually 9 times with GPIO to force any stuck slave to complete its byte.

3. **Missing STOP after NACK.** If a slave NACKs (AF flag set), a STOP must still be issued to release the bus. If STOP is omitted, the bus stays in started state (BUSY=1) and the next transaction hangs. This driver's `wait_or_nack()` handles this automatically — it always issues STOP before returning -1.

4. **TRISE too small for the pull-up resistor.** With large line capacitance and large pull-up resistors, the SCL rise is slow. If TRISE is too small, the I2C controller sees the slow rise as a bus error (BERR). Increase TRISE or reduce pull-up resistor value.

5. **Using PUPDR internal pull-ups at high speed.** The internal pull-ups are ~40 kΩ, fine for 100 kHz over a few centimetres. For 400 kHz or any length beyond 10 cm, use external 4.7 kΩ pull-ups.

## Common Pitfalls & Design Questions

**Q1: Why does I2C use open-drain outputs instead of push-pull like SPI?**

Open-drain allows multiple devices to share one signal line (wired-AND). Any device can pull the line low (by driving its FET), but no device actively drives high — the pull-up resistor does that. This enables: (1) multi-master arbitration where two masters can both start and detect each other; (2) clock-stretching where a slow slave holds SCL low to pause the master; (3) safe connection of 3.3V and 5V devices on the same bus (the line voltage is set by the pull-up). Push-pull drivers cannot do any of these — two push-pull devices at different voltages will fight, potentially destroying both.

**Q2: How does I2C arbitration work without explicit bus mastership?**

Every I2C master monitors the SDA line while it drives it. If master A drives SDA high (releases it, relying on the pull-up) but sees SDA go low (because master B is driving SDA low simultaneously), master A knows it has lost arbitration and backs off. This works because open-drain wired-AND makes "low wins" — the line is only high if all drivers release it. The master that drives the winning (lower-address) bit pattern eventually completes its transaction undisturbed; the other master will retry.

**Q3: What is I2C clock stretching and when does it matter?**

Clock stretching is when a slave holds SCL low after the master releases it, pausing the transfer. The master's SCL output is also open-drain, so it just "waits" for SCL to go high before proceeding. Slaves stretch the clock when they need more time to prepare a response — for example, an EEPROM that needs to complete a write cycle before acknowledging another read, or a sensor that needs to compute a CRC. If your I2C master implementation uses tight polling loops with fixed TRISE timeouts, a clock-stretching slave can cause BERR. Use the SCL=0 condition (check SCL pin state) to detect and wait for stretch completion.
