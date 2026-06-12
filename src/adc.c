#include "adc.h"

/* Pointer to the caller's buffer; updated by DMA, read by adc_get_value. */
static uint16_t *g_adc_buf;

void adc_dma_init(const uint8_t *channels, uint8_t num_channels, uint16_t *buf)
{
    g_adc_buf = buf;

    /* ---- Step 1: Enable clocks ---------------------------------------- */
    RCC->APB2ENR |= RCC_APB2ENR_ADC1EN;
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA2EN;
    (void)RCC->APB2ENR;
    (void)RCC->AHB1ENR;

    /* ---- Step 2: ADC common register (shared by ADC1/2/3) -------------- */
    /*
     * ADCPRE[1:0] = 01 → ADC clock = PCLK2 / 4 = 84 / 4 = 21 MHz.
     * The ADC clock must not exceed 36 MHz (STM32F407 datasheet §5.3.18).
     * Using ÷2 would give 42 MHz — out of spec and causes incorrect conversions.
     *
     * TSVREFE = 1 → enable internal temperature sensor and Vrefint.
     * Required whenever IN16 or IN17 is in the scan sequence.
     */
    ADC123_COMMON->CCR = (1U << ADC_CCR_ADCPRE_Pos)   /* ÷4             */
                        | ADC_CCR_TSVREFE;              /* temp + vrefint */

    /* ---- Step 3: Configure ADC1 ---------------------------------------- */
    ADC1->CR1 = ADC_CR1_SCAN;      /* SCAN=1: convert all channels in sequence */
    /* No interrupt enable; DMA handles data movement. RES[1:0]=00 → 12-bit. */

    ADC1->CR2 = ADC_CR2_CONT       /* continuous mode: restart after last channel */
              | ADC_CR2_DMA        /* route each conversion result to DMA         */
              | ADC_CR2_DDS;       /* DDS=1: keep DMA requests issued after last  */
    /*
     * DDS (DMA Disable Selection): when 1, DMA requests continue to be issued
     * after the last DMA transfer completes. Required for circular/continuous
     * DMA; without it, DMA is disabled after the first sequence and buf stops
     * updating.
     */

    /* ---- Step 4: Build the conversion sequence in SQRx registers ------- */
    /*
     * SQR3 holds positions 1-6 (5 bits each), SQR2 holds 7-12, SQR1 holds 13-16.
     * SQR1[23:20] (L[3:0]) = num_channels - 1 (0 = 1 conversion, 15 = 16).
     */
    ADC1->SQR1 = 0U;
    ADC1->SQR2 = 0U;
    ADC1->SQR3 = 0U;

    for (uint8_t i = 0U; i < num_channels; i++) {
        uint8_t rank = i + 1U;   /* ranks are 1-based */
        if (rank <= 6U) {
            ADC1->SQR3 |= ((uint32_t)channels[i] << ((rank - 1U) * 5U));
        } else if (rank <= 12U) {
            ADC1->SQR2 |= ((uint32_t)channels[i] << ((rank - 7U) * 5U));
        } else {
            ADC1->SQR1 |= ((uint32_t)channels[i] << ((rank - 13U) * 5U));
        }
    }
    ADC1->SQR1 |= ((uint32_t)(num_channels - 1U) << ADC_SQR1_L_Pos);

    /* ---- Step 5: Set sample times -------------------------------------- */
    /*
     * Temperature sensor requires ≥10 µs sampling time (datasheet §5.3.21).
     * At 21 MHz ADC clock, 10 µs = 210 cycles. Use 480 cycles (SMP=111) for
     * channels 16 and 17. External channels use 56 cycles (SMP=011).
     *
     * SMPR1 covers channels 10-18 (3 bits per channel, starting at bit 0 for ch10).
     * SMPR2 covers channels  0-9  (3 bits per channel, starting at bit 0 for ch0).
     * 480-cycle value = 0b111 = 7.
     * 56-cycle value  = 0b011 = 3.
     */
    uint32_t smpr1 = 0U, smpr2 = 0U;
    for (uint8_t i = 0U; i < num_channels; i++) {
        uint8_t ch = channels[i];
        uint32_t smp = (ch == ADC_CH_TEMP || ch == ADC_CH_VREFINT) ? 7U : 3U;
        if (ch >= 10U)
            smpr1 |= (smp << ((ch - 10U) * 3U));
        else
            smpr2 |= (smp << (ch * 3U));
    }
    ADC1->SMPR1 = smpr1;
    ADC1->SMPR2 = smpr2;

    /* ---- Step 6: Configure DMA2 Stream0 Channel0 (ADC1) ---------------- */
    /*
     * STM32F407 DMA request mapping (RM0090 Table 20):
     *   DMA2 Stream0 Channel0 → ADC1
     *
     * CHSEL[2:0] = 0 selects channel 0.
     * MSIZE/PSIZE = 01 → 16-bit (ADC produces 12-bit results in 16-bit words).
     * MINC=1: memory pointer auto-increments after each transfer.
     * PINC=0: peripheral address (ADC1->DR) stays fixed.
     * CIRC=1: circular mode — DMA restarts from M0AR when NDTR reaches 0.
     * DIR[1:0]=00: peripheral→memory direction.
     * PL[1:0]=01: medium priority (can be raised if needed).
     */
    DMA2_Stream0->CR = 0U;   /* disable before configuring */

    DMA2_Stream0->PAR  = (uint32_t)&ADC1->DR;          /* source: ADC data register */
    DMA2_Stream0->M0AR = (uint32_t)buf;                 /* destination: caller buffer */
    DMA2_Stream0->NDTR = num_channels;                  /* transfers per cycle        */

    DMA2_Stream0->CR = (0U   << DMA_SxCR_CHSEL_Pos)    /* channel 0 = ADC1           */
                      | (1U  << DMA_SxCR_MSIZE_Pos)    /* 16-bit memory data size    */
                      | (1U  << DMA_SxCR_PSIZE_Pos)    /* 16-bit peripheral data size*/
                      | DMA_SxCR_MINC                   /* memory increment           */
                      | DMA_SxCR_CIRC                   /* circular mode              */
                      | (1U  << DMA_SxCR_PL_Pos)        /* medium priority            */
                      | DMA_SxCR_EN;                    /* enable                     */

    /* ---- Step 7: Enable ADC and start continuous conversions ----------- */
    /*
     * ADON must be set first (powers up the ADC).
     * A stabilisation time of at least t_STAB (typ 3 µs) is needed before
     * the first conversion. Rather than a precise delay, issuing SWSTART
     * while the ADC is still stabilising just delays the first result.
     * For continuous mode this is harmless.
     *
     * SWSTART triggers the first conversion; after it completes, CONT
     * causes the ADC to immediately start the next sequence automatically.
     */
    ADC1->CR2 |= ADC_CR2_ADON;
    /* Small stabilisation delay (the ADC_CR2_SWSTART write below also
     * acts as a pipeline barrier; on a 168 MHz core ~20 NOPs ≈ 120 ns,
     * the write-to-peripheral crossing the AHB bridge takes ~5 cycles). */
    for (volatile uint32_t d = 0U; d < 100U; d++) __asm volatile("nop");
    ADC1->CR2 |= ADC_CR2_SWSTART;
}

uint16_t adc_get_value(uint8_t channel_index)
{
    return g_adc_buf[channel_index];
}
