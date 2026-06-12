#ifndef SPI_H
#define SPI_H

#include <stdint.h>
#include "stm32f4xx.h"

/*
 * SPI clock phase / polarity modes (CPOL, CPHA).
 * The LIS3DSH accelerometer on DISC1 uses Mode 3.
 */
typedef enum {
    SPI_MODE_0 = 0,   /* CPOL=0, CPHA=0 — idle low,  sample on rising  */
    SPI_MODE_1 = 1,   /* CPOL=0, CPHA=1 — idle low,  sample on falling */
    SPI_MODE_2 = 2,   /* CPOL=1, CPHA=0 — idle high, sample on falling */
    SPI_MODE_3 = 3,   /* CPOL=1, CPHA=1 — idle high, sample on rising  */
} SPI_Mode_t;

/* Clock prescaler divides fPCLK: 2,4,8,16,32,64,128,256 → BR[2:0]=0-7. */
typedef enum {
    SPI_BAUD_DIV2   = 0,
    SPI_BAUD_DIV4   = 1,
    SPI_BAUD_DIV8   = 2,
    SPI_BAUD_DIV16  = 3,
    SPI_BAUD_DIV32  = 4,
    SPI_BAUD_DIV64  = 5,
    SPI_BAUD_DIV128 = 6,
    SPI_BAUD_DIV256 = 7,
} SPI_Baud_t;

/*
 * Initialize the SPI peripheral as full-duplex master, 8-bit frames,
 * MSB first. The caller must have configured SCK/MISO/MOSI GPIO pins
 * as the correct alternate function before calling spi_init.
 * Software NSS management is used (SSM=1, SSI=1); the caller drives
 * the chip-select line manually via gpio_write_pin.
 */
void    spi_init(SPI_TypeDef *spi, SPI_Mode_t mode, SPI_Baud_t baud);

/*
 * Blocking full-duplex byte transfer. Sends `tx` and simultaneously
 * returns the byte shifted in on MISO. The peripheral must be selected
 * (CS low) before calling and de-selected after.
 */
uint8_t spi_transfer(SPI_TypeDef *spi, uint8_t tx);

#endif /* SPI_H */
