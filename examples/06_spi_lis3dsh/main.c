#include <stdint.h>
#include "rcc.h"
#include "gpio.h"
#include "systick.h"
#include "spi.h"
#include "uart.h"

/*
 * LIS3DSH accelerometer on STM32F407G-DISC1 (via SPI1).
 *
 * Hardware connections (from schematic):
 *   PE3  — CS (active-low, driven as GPIO output)
 *   PA5  — SPI1_SCK  (AF5)
 *   PA6  — SPI1_MISO (AF5)
 *   PA7  — SPI1_MOSI (AF5)
 *
 * LIS3DSH SPI: Mode 3 (CPOL=1, CPHA=1), max clock 10 MHz.
 * SPI1 is on APB2 (84 MHz). BR=DIV16 → 84/16 = 5.25 MHz (within spec).
 *
 * Protocol:
 *   Read:  CS↓, 0x80|addr, dummy byte → byte from sensor, CS↑
 *   Write: CS↓, 0x00|addr, data byte, CS↑
 *
 * Key registers:
 *   0x0F — WHO_AM_I  (expected: 0x3F)
 *   0x20 — CTRL_REG4 (ODR/axes enable)
 *   0x28 — OUT_X_L   (little-endian 16-bit XYZ follow in 0x28-0x2D)
 *
 * The example verifies WHO_AM_I, configures 100 Hz 2g range, reads
 * X/Y/Z acceleration, and prints via USART2 in milli-g.
 */

/* LIS3DSH register addresses */
#define LIS_WHO_AM_I   0x0FU
#define LIS_CTRL_REG4  0x20U
#define LIS_CTRL_REG5  0x24U
#define LIS_OUT_X_L    0x28U

#define LIS_CS_PORT  GPIOE
#define LIS_CS_PIN   3U

#define CS_LOW()   gpio_write_pin(LIS_CS_PORT, LIS_CS_PIN, 0U)
#define CS_HIGH()  gpio_write_pin(LIS_CS_PORT, LIS_CS_PIN, 1U)

static uint8_t lis_read_reg(uint8_t addr)
{
    CS_LOW();
    spi_transfer(SPI1, 0x80U | addr);   /* read flag: bit7=1 */
    uint8_t val = spi_transfer(SPI1, 0x00U);
    CS_HIGH();
    return val;
}

static void lis_write_reg(uint8_t addr, uint8_t val)
{
    CS_LOW();
    spi_transfer(SPI1, 0x00U | addr);   /* write flag: bit7=0 */
    spi_transfer(SPI1, val);
    CS_HIGH();
}

static void spi1_gpio_init(void)
{
    rcc_gpio_clk_enable(GPIOA);
    rcc_gpio_clk_enable(GPIOE);

    /* PA5=SCK, PA6=MISO, PA7=MOSI — all AF5 */
    GPIO_Config_t sck = { .pin=5U, .mode=GPIO_MODE_AF, .otype=GPIO_OTYPE_PP,
                           .speed=GPIO_SPEED_HIGH, .pupd=GPIO_PUPD_NONE, .af=5U };
    GPIO_Config_t miso = { .pin=6U, .mode=GPIO_MODE_AF, .otype=GPIO_OTYPE_PP,
                            .speed=GPIO_SPEED_HIGH, .pupd=GPIO_PUPD_NONE, .af=5U };
    GPIO_Config_t mosi = { .pin=7U, .mode=GPIO_MODE_AF, .otype=GPIO_OTYPE_PP,
                            .speed=GPIO_SPEED_HIGH, .pupd=GPIO_PUPD_NONE, .af=5U };
    gpio_init(GPIOA, &sck);
    gpio_init(GPIOA, &miso);
    gpio_init(GPIOA, &mosi);

    /* PE3 = CS, output high (deselected) */
    GPIO_Config_t cs = { .pin=LIS_CS_PIN, .mode=GPIO_MODE_OUTPUT, .otype=GPIO_OTYPE_PP,
                          .speed=GPIO_SPEED_HIGH, .pupd=GPIO_PUPD_NONE, .af=0U };
    gpio_init(LIS_CS_PORT, &cs);
    CS_HIGH();
}

static void uart2_gpio_init(void)
{
    rcc_gpio_clk_enable(GPIOA);
    GPIO_Config_t tx = { .pin=2U, .mode=GPIO_MODE_AF, .otype=GPIO_OTYPE_PP,
                          .speed=GPIO_SPEED_HIGH, .pupd=GPIO_PUPD_PU, .af=7U };
    GPIO_Config_t rx = { .pin=3U, .mode=GPIO_MODE_AF, .otype=GPIO_OTYPE_PP,
                          .speed=GPIO_SPEED_HIGH, .pupd=GPIO_PUPD_PU, .af=7U };
    gpio_init(GPIOA, &tx);
    gpio_init(GPIOA, &rx);
}

/* Minimal itoa for signed 16-bit values (no printf dependency). */
static void print_int16(USART_TypeDef *u, int16_t v)
{
    char buf[8];
    int  i = 0;
    if (v < 0) { uart_putc(u, '-'); v = (int16_t)(-v); }
    do { buf[i++] = '0' + (v % 10); v /= 10; } while (v);
    while (i--) uart_putc(u, buf[i]);
}

int main(void)
{
    rcc_init_168mhz();
    systick_init(1000U);

    spi1_gpio_init();
    uart2_gpio_init();

    spi_init(SPI1, SPI_MODE_3, SPI_BAUD_DIV16);
    uart_init(USART2, 115200U);

    uart_puts(USART2, "\r\nLIS3DSH SPI demo\r\n");

    uint8_t who = lis_read_reg(LIS_WHO_AM_I);
    uart_puts(USART2, "WHO_AM_I=0x");
    uart_putc(USART2, "0123456789ABCDEF"[who >> 4]);
    uart_putc(USART2, "0123456789ABCDEF"[who & 0xF]);
    uart_puts(USART2, (who == 0x3FU) ? "  OK\r\n" : "  FAIL (check wiring)\r\n");

    /* CTRL_REG4: ODR=100Hz (0110), BDU=0, XYEN=1, ZEN=1 → 0x67 */
    lis_write_reg(LIS_CTRL_REG4, 0x67U);
    /* CTRL_REG5: full-scale ±2g (default), anti-alias filter 200 Hz → 0x00 */
    lis_write_reg(LIS_CTRL_REG5, 0x00U);

    systick_delay_ms(10U);   /* one ODR period for first sample to be ready */

    while (1) {
        /* Read 6 bytes: X_L, X_H, Y_L, Y_H, Z_L, Z_H (auto-increment not available
         * on LIS3DSH without MS bit in addr; read each register individually). */
        int16_t x = (int16_t)((uint16_t)lis_read_reg(LIS_OUT_X_L) |
                               ((uint16_t)lis_read_reg(LIS_OUT_X_L + 1U) << 8));
        int16_t y = (int16_t)((uint16_t)lis_read_reg(LIS_OUT_X_L + 2U) |
                               ((uint16_t)lis_read_reg(LIS_OUT_X_L + 3U) << 8));
        int16_t z = (int16_t)((uint16_t)lis_read_reg(LIS_OUT_X_L + 4U) |
                               ((uint16_t)lis_read_reg(LIS_OUT_X_L + 5U) << 8));

        /* Sensitivity: 0.06 mg/LSB at ±2g full scale.
         * Scale to mg: (raw * 6) / 100  (avoids float). */
        int16_t xmg = (int16_t)((x * 6) / 100);
        int16_t ymg = (int16_t)((y * 6) / 100);
        int16_t zmg = (int16_t)((z * 6) / 100);

        uart_puts(USART2, "X=");  print_int16(USART2, xmg);
        uart_puts(USART2, " Y="); print_int16(USART2, ymg);
        uart_puts(USART2, " Z="); print_int16(USART2, zmg);
        uart_puts(USART2, " mg\r\n");

        systick_delay_ms(100U);
    }
}
