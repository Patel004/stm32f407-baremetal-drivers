# SPI — Serial Peripheral Interface

## Register Init Sequence

```
1. RCC->APBxENR |= SPIxEN         // enable peripheral clock + read-back
2. spi->CR1 = 0                   // ensure SPE=0 (disabled) before config
3. spi->CR1 = MSTR | SSM | SSI | CPOL | CPHA | BR | SPE
4. spi->CR2 = 0                   // no DMA, no interrupts
```

### Why each step is in this order

**Step 2 (disable before configuring)**: RM0090 §28.3.7: "It is not allowed to write to CR1 while the SPI is enabled (SPE=1)." Many CR1 fields are latched at enable time; writing them while enabled produces undefined behaviour.

**SSM=1 + SSI=1 (software NSS management)**: When SSM=0 (hardware NSS), the NSS pin controls slave selection automatically. For a multi-slave bus where CS lines are managed manually with GPIO, SSM=1 tells the SPI block to ignore the NSS pin. Additionally, SSI=1 forces the internal NSS signal high; without it, the SPI block sees NSS=low (driven by NSS pin's reset-default input mode), sets MODF (Mode Fault), and self-disables. This is the most common "SPI initialised but doesn't work" bug.

**CPOL and CPHA**: Four SPI modes exist based on clock idle state (CPOL) and sampling edge (CPHA). The LIS3DSH uses Mode 3 (CPOL=1, CPHA=1): clock idles high, data is sampled on the rising edge of SCK. Getting the mode wrong means the receiver samples in the wrong phase — every byte received is garbage, with no error flag.

**SPE=1 set last**: All clock, polarity, and data format configuration must be set before SPE. Enabling first then configuring can clock-glitch the SCK line and confuse connected peripherals.

## SPI Clock Rate (SPI1 / LIS3DSH)

```
SPI1 on APB2 = 84 MHz
BR[2:0] = 011 → fPCLK / 16 = 84 / 16 = 5.25 MHz
LIS3DSH max SPI clock = 10 MHz  ← 5.25 MHz is safe
```

Choosing ÷8 (10.5 MHz) exceeds the device spec. Always check the slave's minimum clock cycle time in its datasheet.

## Full-Duplex Transfer Sequence

```
while TXE == 0: wait     // shift register has room for a new byte
write DR = tx_byte        // triggers SCK and shifts tx_byte out on MOSI
while RXNE == 0: wait    // shift register has received a full byte
rx_byte = read DR         // reading DR clears RXNE
```

**Why wait for TXE before writing?** If DR is written while TXE=0, the byte being shifted (in the internal shift register) is still in progress. A second write would corrupt the current frame by loading DR prematurely into the shift register. TXE=1 means the previous DR write has been moved to the shift register and DR is safe to refill.

**Why wait for RXNE after writing?** The receive and transmit shift registers run simultaneously. One write of DR starts `n` SCK pulses; RXNE goes high when all `n` bits have been received. Reading DR before RXNE is set returns the previous frame's data — the classic "off-by-one" SPI bug.

## LIS3DSH Protocol

```
Read one register:
  CS↓
  send 0x80 | addr    (bit7=1 = read)
  send 0x00           (clock in the response byte)
  CS↑

Write one register:
  CS↓
  send 0x00 | addr    (bit7=0 = write)
  send data_byte
  CS↑
```

The CS pulse must bracket the entire transaction. Releasing CS between the address byte and data byte resets the LIS3DSH's state machine.

## Common Bugs

1. **SSI=0 with SSM=1.** MODF fires, SPI self-disables, all subsequent transfers are silent no-ops. Symptom: CS toggles, SCK never moves.

2. **Wrong CPOL/CPHA for the target device.** Received bytes are garbage; no error flag. Always check the sensor's SPI mode in its datasheet timing diagram.

3. **Reading DR before RXNE.** Returns the previous frame's byte or 0x00, creating an off-by-one register read error (every register appears to contain the value of the previous register).

4. **Using the wrong SPI bus or AF number.** SPI1 uses AF5 on PA5/PA6/PA7; SPI2 uses AF5 on PB13/14/15; SPI3 uses AF6. Mixing them produces no SCK output.

5. **Not waiting for BSY=0 before releasing CS for multi-byte transactions.** BSY stays high while the shift register is active. Asserting CS high while BSY=1 truncates the last byte.

## Common Pitfalls & Design Questions

**Q1: SPI is full-duplex — transmit and receive happen simultaneously. How does your `spi_transfer` function handle this?**

A single write to DR starts the SCK pulses. During those pulses, the MOSI pin shifts `tx` out MSB-first while MISO shifts bits into the receive shift register simultaneously. After `n` SCK pulses (n = word length = 8 bits), TXE goes high (DR is empty, shift register has a new value) and RXNE goes high (receive shift register has moved to DR). The sequence wait-TXE → write-DR → wait-RXNE → read-DR handles one complete full-duplex byte exchange in exactly one SPI frame.

**Q2: Why use software CS (GPIO) instead of hardware NSS for multi-slave SPI?**

Hardware NSS works well for exactly one slave — the NSS pin goes low when SPE=1 and the master starts transferring. For multiple slaves you need multiple chip-select lines; the SPI block has only one NSS pin. Software CS with GPIO output pins gives full control: any number of slaves, any CS polarity, and the ability to hold CS low across multiple SPI transactions (required by some devices for burst reads).

**Q3: How would you move SPI to DMA to avoid blocking the CPU on every byte?**

Configure DMA to service both the TX (memory→SPI_DR) and RX (SPI_DR→memory) paths. Enable DMA in SPI_CR2 (TXDMAEN, RXDMAEN). Configure two DMA streams: one from a TX buffer to SPI1->DR (peripheral direction), one from SPI1->DR to an RX buffer (memory direction). Set a DMA transfer-complete interrupt on the RX stream (the slower of the two — RX completes last). The CPU sets up the DMA descriptors and returns; the interrupt fires when all bytes are done. For the LIS3DSH at 5.25 MHz, DMA makes sense for multi-byte reads (e.g., 6-byte XYZ burst) where blocking wastes ~9 µs of 168 MHz CPU time.
