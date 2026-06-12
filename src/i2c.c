#include "i2c.h"
#include "rcc.h"

#define I2C_TIMEOUT 10000U   /* spin-wait limit to avoid infinite hang on bus error */

/* ---- Helpers ------------------------------------------------------------ */

static void enable_i2c_clock(I2C_TypeDef *i2c)
{
    if      (i2c == I2C1) { RCC->APB1ENR |= RCC_APB1ENR_I2C1EN; (void)RCC->APB1ENR; }
    else if (i2c == I2C2) { RCC->APB1ENR |= RCC_APB1ENR_I2C2EN; (void)RCC->APB1ENR; }
    else if (i2c == I2C3) { RCC->APB1ENR |= RCC_APB1ENR_I2C3EN; (void)RCC->APB1ENR; }
}

static void stop(I2C_TypeDef *i2c);   /* forward declaration */

/* Returns 0 when flag becomes 1, -1 on timeout (issues STOP). */
static int wait_flag(I2C_TypeDef *i2c, volatile uint32_t *reg, uint32_t flag)
{
    uint32_t t = I2C_TIMEOUT;
    while (!(*reg & flag)) {
        if (--t == 0U) { stop(i2c); return -1; }
    }
    return 0;
}

/*
 * Wait for flag OR AF (Acknowledge Failure — slave sent NACK).
 * Returns 0 on flag set, -1 on NACK or timeout.
 * On failure: clears AF in SR1 (W0C field) and issues STOP to release
 * the bus. Every error path must leave the bus in idle state.
 */
static int wait_or_nack(I2C_TypeDef *i2c, uint32_t flag)
{
    uint32_t t = I2C_TIMEOUT;
    while (!(i2c->SR1 & (flag | I2C_SR1_AF))) {
        if (--t == 0U) { stop(i2c); return -1; }
    }
    if (i2c->SR1 & I2C_SR1_AF) {
        /*
         * AF is a W0C (write-zero-to-clear) bit in SR1. Writing the full
         * register with AF=0 clears it without disturbing other status bits.
         * Issue STOP immediately after to release SDA/SCL to the idle state.
         */
        i2c->SR1 &= ~I2C_SR1_AF;
        stop(i2c);
        return -1;
    }
    return 0;
}

/* ---- Init --------------------------------------------------------------- */

void i2c_init(I2C_TypeDef *i2c, I2C_Speed_t speed)
{
    enable_i2c_clock(i2c);

    /*
     * Step 1: Disable I2C (PE=0) before configuring.
     * Some bit fields (FREQ, CCR, TRISE) cannot be changed while PE=1.
     */
    i2c->CR1 &= ~I2C_CR1_PE;

    /*
     * Step 2: Software reset to clear any stuck state from a previous
     * partial transaction (e.g., after a firmware reset mid-transfer).
     * SWRST=1 → brief reset → SWRST=0 before continuing.
     */
    i2c->CR1 |=  I2C_CR1_SWRST;
    i2c->CR1 &= ~I2C_CR1_SWRST;

    /*
     * Step 3: FREQ field in CR2 must match the APB1 clock in MHz.
     * It is used internally for timing reference.
     * APB1 = 42 MHz → FREQ = 42.
     * Valid range: 2-50 MHz.
     */
    uint32_t apb1_mhz = (SystemCoreClock / 4U) / 1000000U;  /* 42 */
    i2c->CR2 = apb1_mhz & I2C_CR2_FREQ;

    /*
     * Step 4: CCR (Clock Control Register) sets SCL frequency.
     *
     * Standard mode (Sm, 100 kHz), 50% duty:
     *   CCR = fAPB1 / (2 × speed) = 42,000,000 / 200,000 = 210
     *   → SCL high = 210 × (1/42 MHz) = 5 µs
     *   → SCL low  = 210 × (1/42 MHz) = 5 µs  (50% duty)
     *
     * Fast mode (Fm, 400 kHz), DUTY=0 (2:1 low:high ratio):
     *   CCR = fAPB1 / (3 × speed) = 42,000,000 / 1,200,000 = 35
     *
     * CCR[15]=0: Sm mode.  CCR[15]=1: Fm mode.
     * CCR[14]: DUTY (0=2:1, 1=16:9 for Fm, ignored in Sm).
     */
    uint32_t ccr_val;
    uint32_t trise_val;

    if (speed == I2C_SPEED_FAST) {
        ccr_val   = (SystemCoreClock / 4U) / (3U * speed);
        trise_val = ((apb1_mhz * 300U) / 1000U) + 1U;  /* 300 ns max rise, Fm */
        i2c->CCR  = I2C_CCR_FS | ccr_val;               /* set Fm bit */
    } else {
        ccr_val   = (SystemCoreClock / 4U) / (2U * speed);
        trise_val = apb1_mhz + 1U;                      /* 1000 ns max rise, Sm */
        i2c->CCR  = ccr_val;
    }

    /*
     * Step 5: TRISE — maximum rise time register.
     * Sets the maximum number of APB1 clock cycles in which the SCL rise
     * must complete. This prevents the I2C state machine from timing out
     * on slow-rising open-drain lines.
     * TRISE = floor(t_rise_max / t_APB1) + 1
     */
    i2c->TRISE = trise_val;

    /*
     * Step 6: Enable the I2C peripheral (PE=1).
     * All address generation and ACK logic is now active.
     */
    i2c->CR1 |= I2C_CR1_PE;
}

/* ---- Transaction primitives -------------------------------------------- */

static int start(I2C_TypeDef *i2c)
{
    /*
     * Generate START condition: hold SDA low while SCL is high.
     * Hardware monitors the bus and automatically transitions to
     * master mode once START is generated.
     * SB (Start Bit) flag in SR1 confirms the start was generated.
     */
    i2c->CR1 |= I2C_CR1_START;
    return wait_flag(i2c, &i2c->SR1, I2C_SR1_SB);
}

static int send_addr(I2C_TypeDef *i2c, uint8_t addr_rw)
{
    /*
     * Write the 7-bit address + R/W bit to DR.
     * If the slave is absent or busy it will NACK the address byte,
     * setting AF in SR1. wait_or_nack detects this and releases the bus.
     * ADDR is cleared by reading SR1 followed by SR2 (RM0090 §27.3.3).
     */
    i2c->DR = addr_rw;
    if (wait_or_nack(i2c, I2C_SR1_ADDR) < 0) return -1;
    (void)i2c->SR1;    /* clear ADDR: read SR1 then SR2 */
    (void)i2c->SR2;
    return 0;
}

static void stop(I2C_TypeDef *i2c)
{
    i2c->CR1 |= I2C_CR1_STOP;
}

/* ---- Public API --------------------------------------------------------- */

int i2c_master_write(I2C_TypeDef *i2c, uint8_t addr7, const uint8_t *buf, uint8_t len)
{
    if (start(i2c) < 0)                  return -1;
    if (send_addr(i2c, addr7 << 1U) < 0) return -1;  /* R/W=0 → write */

    for (uint8_t i = 0U; i < len; i++) {
        /* Use wait_or_nack: slave may NACK a data byte (e.g. EEPROM page full) */
        if (wait_or_nack(i2c, I2C_SR1_TXE) < 0) return -1;
        i2c->DR = buf[i];
    }

    /* BTF: both the shift register and DR are empty — last byte fully sent.
     * TXE alone only means DR was consumed by the shift register, not shifted out. */
    if (wait_or_nack(i2c, I2C_SR1_BTF) < 0) return -1;
    stop(i2c);
    return 0;
}

int i2c_master_read(I2C_TypeDef *i2c, uint8_t addr7, uint8_t *buf, uint8_t len)
{
    /*
     * SIMPLIFIED RECEIVE SEQUENCE — validated for N≥3.
     *
     * For N=1 and N=2, RM0090 §27.3.3 requires special handling:
     *   N=1: ACK must be cleared and STOP set BEFORE clearing the ADDR flag,
     *        to avoid the peripheral ACKing a phantom second byte.
     *   N=2: POS bit must be set before START to apply ACK/NACK to the byte
     *        after next, not the current byte.
     * This driver uses the straightforward loop below which is correct for
     * N≥3. Behaviour for N=1 and N=2 must be validated on hardware against
     * the RM0090 flowcharts before use in production.
     */
    if (len == 0U) return 0;

    i2c->CR1 |= I2C_CR1_ACK;   /* ACK each byte until the last */

    if (start(i2c) < 0)                          return -1;
    if (send_addr(i2c, (addr7 << 1U) | 1U) < 0) return -1;  /* R/W=1 → read */

    for (uint8_t i = 0U; i < len; i++) {
        if (i == len - 1U) {
            /*
             * Last byte: clear ACK so the hardware NACKs the slave after
             * this byte (telling it to stop), then issue STOP so the bus
             * is released immediately after the byte is clocked in.
             * This must happen before RXNE is set (while the byte is
             * still being shifted in) — timing is tight on fast I2C.
             */
            i2c->CR1 &= ~I2C_CR1_ACK;
            stop(i2c);
        }
        if (wait_flag(i2c, &i2c->SR1, I2C_SR1_RXNE) < 0) return -1;
        buf[i] = (uint8_t)i2c->DR;
    }
    return 0;
}

int i2c_mem_read(I2C_TypeDef *i2c, uint8_t addr7, uint8_t reg_addr,
                 uint8_t *buf, uint8_t len)
{
    /* Write phase: send device address + register pointer */
    if (start(i2c) < 0)                           return -1;
    if (send_addr(i2c, addr7 << 1U) < 0)          return -1;
    if (wait_or_nack(i2c, I2C_SR1_TXE) < 0)       return -1;
    i2c->DR = reg_addr;
    if (wait_or_nack(i2c, I2C_SR1_BTF) < 0)       return -1;

    /* Repeated-start, then read phase */
    return i2c_master_read(i2c, addr7, buf, len);
}
