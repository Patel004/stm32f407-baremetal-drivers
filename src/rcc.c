#include "rcc.h"

uint32_t SystemCoreClock = 16000000U; /* HSI reset default */

void rcc_init_168mhz(void)
{
    /*
     * ----------------------------------------------------------------
     * Step 1: Enable HSE and wait for it to stabilise.
     *
     * HSE is an external crystal (8 MHz on the DISC1 board). The
     * internal HSI (16 MHz RC) is the reset default and is less
     * accurate (~±1 % vs ±20-50 ppm for a crystal).
     * ----------------------------------------------------------------
     */
    RCC->CR |= RCC_CR_HSEON;
    while (!(RCC->CR & RCC_CR_HSERDY))
        ;

    /*
     * ----------------------------------------------------------------
     * Step 2: Set Flash latency BEFORE increasing the clock speed.
     *
     * Flash read timing is fixed in silicon; it cannot respond faster
     * than ~6 ns per access. At 168 MHz the CPU issues a new fetch
     * every ~6 ns, so the Flash needs exactly 5 extra wait states.
     *
     * RM0090 Table 10 (VDD 2.7-3.6 V):
     *   0 WS → HCLK ≤  30 MHz
     *   1 WS → HCLK ≤  60 MHz
     *   2 WS → HCLK ≤  90 MHz
     *   3 WS → HCLK ≤ 120 MHz
     *   4 WS → HCLK ≤ 150 MHz
     *   5 WS → HCLK ≤ 168 MHz  ← our target
     *
     * If we raised the clock first and set wait states second, the CPU
     * would be running faster than Flash can serve, causing incorrect
     * instruction fetches — silent data corruption, not a fault.
     *
     * PRFTEN (prefetch) lets the Flash AHB interface read 128-bit wide
     * (two 64-bit Thumb-2 instructions at once), hiding latency behind
     * the bus width. ICEN/DCEN enable the 64-line instruction and data
     * caches that further reduce effective wait-state penalty.
     * ----------------------------------------------------------------
     */
    FLASH->ACR = FLASH_ACR_LATENCY_5WS
               | FLASH_ACR_PRFTEN
               | FLASH_ACR_ICEN
               | FLASH_ACR_DCEN;

    /* Confirm the latency field was accepted before continuing. */
    while ((FLASH->ACR & FLASH_ACR_LATENCY) != FLASH_ACR_LATENCY_5WS)
        ;

    /*
     * ----------------------------------------------------------------
     * Step 3: Configure the main PLL.
     *
     * Derivation (HSE = 8 MHz):
     *   VCO_in  = HSE  / PLLM = 8  /   4 =   2 MHz  (target: 2 MHz)
     *   VCO_out = VCO_in × PLLN = 2 × 168 = 336 MHz  (range: 100-432)
     *   SYSCLK  = VCO_out / PLLP = 336 /   2 = 168 MHz
     *   USB_CLK = VCO_out / PLLQ = 336 /   7 =  48 MHz (USB spec)
     *
     * PLLP encoding in PLLCFGR[17:16]: 00=÷2, 01=÷4, 10=÷6, 11=÷8.
     * We want ÷2, so PLLP bits = 0b00.
     *
     * PLLSRC bit selects HSE (1) or HSI (0).
     * ----------------------------------------------------------------
     */
    RCC->PLLCFGR = (4U  << RCC_PLLCFGR_PLLM_Pos)   /* PLLM = 4  */
                 | (168U << RCC_PLLCFGR_PLLN_Pos)   /* PLLN = 168 */
                 | (0U  << RCC_PLLCFGR_PLLP_Pos)    /* PLLP = /2 (00) */
                 | RCC_PLLCFGR_PLLSRC_HSE            /* source = HSE */
                 | (7U  << RCC_PLLCFGR_PLLQ_Pos);   /* PLLQ = 7  */

    /* Enable PLL and wait for lock. */
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY))
        ;

    /*
     * ----------------------------------------------------------------
     * Step 4: Set AHB / APB bus prescalers.
     *
     * These must be configured before switching SYSCLK to PLL so that
     * no peripheral ever sees a clock above its rated maximum.
     *
     * HPRE[7:4]   = 0000 → AHB  = SYSCLK / 1 = 168 MHz
     * PPRE1[12:10]= 101  → APB1 = AHB    / 4 =  42 MHz (max 42 MHz)
     * PPRE2[15:13]= 100  → APB2 = AHB    / 2 =  84 MHz (max 84 MHz)
     *
     * RCC_CFGR_PPRE1_DIV4 and RCC_CFGR_PPRE2_DIV2 are defined in the
     * CMSIS header as the correct bit patterns.
     * ----------------------------------------------------------------
     */
    RCC->CFGR = RCC_CFGR_HPRE_DIV1      /* AHB  prescaler = 1   */
              | RCC_CFGR_PPRE1_DIV4     /* APB1 prescaler = 4   */
              | RCC_CFGR_PPRE2_DIV2;    /* APB2 prescaler = 2   */

    /*
     * ----------------------------------------------------------------
     * Step 5: Switch SYSCLK source to PLL.
     *
     * SW[1:0] = 10 selects PLL. SWS[3:2] in CFGR is the hardware
     * confirmation that the switch completed; poll it to avoid issuing
     * instructions at an intermediate clock rate.
     * ----------------------------------------------------------------
     */
    RCC->CFGR |= RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL)
        ;

    /* Update the software clock variable for anything that uses it
     * (e.g., future UART baud-rate calculations). */
    SystemCoreClock = 168000000U;
}

void rcc_gpio_clk_enable(GPIO_TypeDef *port)
{
    /*
     * RCC_AHB1ENR bit positions map linearly to GPIO ports:
     *   bit 0 = GPIOA, bit 1 = GPIOB, …, bit 8 = GPIOI.
     * Each port's base address is 0x400 apart starting from GPIOA_BASE,
     * so the bit index is recoverable from the pointer arithmetic below.
     * This avoids a switch/case for every possible port.
     */
    uint32_t bit = ((uint32_t)port - GPIOA_BASE) / 0x400U;
    RCC->AHB1ENR |= (1U << bit);

    /*
     * Read-back ensures the peripheral clock is active before the caller
     * touches a peripheral register. Without this, the very first
     * register write can arrive at the peripheral bus before the clock
     * gate opens, and the write is silently lost.
     */
    (void)RCC->AHB1ENR;
}
