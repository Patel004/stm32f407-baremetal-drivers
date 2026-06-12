#include "spi.h"

static void enable_spi_clock(SPI_TypeDef *spi)
{
    /* SPI1 on APB2, SPI2/3 on APB1 */
    if      (spi == SPI1) { RCC->APB2ENR |= RCC_APB2ENR_SPI1EN; (void)RCC->APB2ENR; }
    else if (spi == SPI2) { RCC->APB1ENR |= RCC_APB1ENR_SPI2EN; (void)RCC->APB1ENR; }
    else if (spi == SPI3) { RCC->APB1ENR |= RCC_APB1ENR_SPI3EN; (void)RCC->APB1ENR; }
}

void spi_init(SPI_TypeDef *spi, SPI_Mode_t mode, SPI_Baud_t baud)
{
    enable_spi_clock(spi);

    /*
     * Disable the SPI before configuring (SPE=0).
     * CR1 fields are only safely written when SPE=0.
     */
    spi->CR1 = 0U;

    /*
     * Build CR1 in one write:
     *
     *   MSTR  — master mode
     *   SSM   — software slave management: NSS pin not used by hardware
     *   SSI   — internal NSS = high (forces NSS high in master mode when SSM=1;
     *            without SSI=1, MODF (mode-fault) triggers and disables SPI)
     *   CPOL  — clock polarity (from mode enum, bit 1)
     *   CPHA  — clock phase    (from mode enum, bit 0)
     *   BR    — baud rate prescaler (3 bits)
     *   DFF=0 — 8-bit frames (0 = 8-bit, 1 = 16-bit)
     *   LSBFIRST=0 — MSB first (standard for most sensors)
     *   SPE   — enable SPI (set last so all config is in place)
     */
    uint32_t cpol = ((uint32_t)mode >> 1U) & 1U;
    uint32_t cpha = ((uint32_t)mode)       & 1U;

    spi->CR1 = SPI_CR1_MSTR
             | SPI_CR1_SSM
             | SPI_CR1_SSI
             | (cpol << SPI_CR1_CPOL_Pos)
             | (cpha << SPI_CR1_CPHA_Pos)
             | ((uint32_t)baud << SPI_CR1_BR_Pos)
             | SPI_CR1_SPE;

    /* CR2 = 0: no DMA, no interrupts, RXNE threshold = 8-bit. */
    spi->CR2 = 0U;
}

uint8_t spi_transfer(SPI_TypeDef *spi, uint8_t tx)
{
    /*
     * SPI full-duplex operation:
     *   1. Wait for TXE  — transmit buffer empty; safe to write DR.
     *   2. Write DR      — starts clock generation and shifts data out.
     *   3. Wait for RXNE — receive buffer not empty; data has arrived.
     *   4. Read DR       — clears RXNE and returns the received byte.
     *
     * The TXE→write→RXNE→read sequence ensures we never overwrite DR
     * while a transfer is in progress (which would corrupt the frame)
     * and never read DR before the frame is complete (which returns
     * stale data from the previous transfer).
     */
    while (!(spi->SR & SPI_SR_TXE))
        ;
    spi->DR = tx;

    while (!(spi->SR & SPI_SR_RXNE))
        ;
    return (uint8_t)spi->DR;
}
