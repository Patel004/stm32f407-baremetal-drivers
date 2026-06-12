#include <stdint.h>
#include "rcc.h"
#include "gpio.h"
#include "systick.h"
#include "uart.h"
#include "i2c.h"

/*
 * I2C bus scanner — probes all 128 addresses and reports which devices ACK.
 *
 * I2C1 connections (STM32F407G-DISC1 expansion header):
 *   PB6 — I2C1_SCL (AF4, open-drain, pull-up required externally or PUPDR_PU)
 *   PB9 — I2C1_SDA (AF4, open-drain, pull-up required externally or PUPDR_PU)
 *
 * USART2 (PA2=TX, PA3=RX) prints results at 115200.
 *
 * A device is "present" if it ACKs its own address during the address phase.
 * We detect this by checking for ADDR flag; NACK sets AF (Ack Failure) in SR1.
 */

static void i2c1_gpio_init(void)
{
    rcc_gpio_clk_enable(GPIOB);

    GPIO_Config_t scl = {
        .pin   = 6U,
        .mode  = GPIO_MODE_AF,
        .otype = GPIO_OTYPE_OD,    /* open-drain: required for I2C */
        .speed = GPIO_SPEED_HIGH,
        .pupd  = GPIO_PUPD_PU,     /* internal pull-up (~40 kΩ, sufficient for short buses) */
        .af    = 4U,               /* AF4 = I2C1/2/3 on these pins */
    };
    GPIO_Config_t sda = {
        .pin   = 9U,
        .mode  = GPIO_MODE_AF,
        .otype = GPIO_OTYPE_OD,
        .speed = GPIO_SPEED_HIGH,
        .pupd  = GPIO_PUPD_PU,
        .af    = 4U,
    };
    gpio_init(GPIOB, &scl);
    gpio_init(GPIOB, &sda);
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

static void print_hex8(USART_TypeDef *u, uint8_t v)
{
    uart_putc(u, "0123456789ABCDEF"[v >> 4]);
    uart_putc(u, "0123456789ABCDEF"[v & 0xF]);
}

/* Attempt to contact a device at addr7; returns 1 if ACK received. */
static int probe(I2C_TypeDef *i2c, uint8_t addr7)
{
    /* Attempt a zero-length write: START + address + STOP.
     * If the device ACKs its address, ADDR flag sets.
     * If no device, AF (Ack Failure) flag sets instead. */
    i2c->CR1 |= I2C_CR1_START;
    uint32_t t = 50000U;
    while (!(I2C1->SR1 & (I2C_SR1_SB))) { if (--t == 0U) return 0; }

    i2c->DR = (uint8_t)(addr7 << 1U);   /* write direction */

    t = 50000U;
    while (!(I2C1->SR1 & (I2C_SR1_ADDR | I2C_SR1_AF))) {
        if (--t == 0U) break;
    }

    int present = (I2C1->SR1 & I2C_SR1_ADDR) ? 1 : 0;
    if (present) {
        (void)I2C1->SR1;
        (void)I2C1->SR2;   /* clear ADDR */
    } else {
        I2C1->SR1 &= ~I2C_SR1_AF;   /* clear AF */
    }
    i2c->CR1 |= I2C_CR1_STOP;
    systick_delay_ms(1U);
    return present;
}

int main(void)
{
    rcc_init_168mhz();
    systick_init(1000U);

    uart2_gpio_init();
    uart_init(USART2, 115200U);

    i2c1_gpio_init();
    i2c_init(I2C1, I2C_SPEED_STANDARD);

    uart_puts(USART2, "\r\nI2C1 bus scan (100 kHz)\r\n");
    uart_puts(USART2, "     0  1  2  3  4  5  6  7  8  9  A  B  C  D  E  F\r\n");

    uint8_t found = 0U;
    for (uint8_t row = 0U; row < 8U; row++) {
        uart_putc(USART2, '0' + row);
        uart_putc(USART2, 'x');
        uart_putc(USART2, ' ');
        for (uint8_t col = 0U; col < 16U; col++) {
            uint8_t addr = (row << 4U) | col;
            if (addr < 4U || addr > 119U) {
                uart_puts(USART2, "   ");   /* reserved addresses */
            } else if (probe(I2C1, addr)) {
                uart_putc(USART2, ' ');
                print_hex8(USART2, addr);
                found++;
            } else {
                uart_puts(USART2, " --");
            }
        }
        uart_puts(USART2, "\r\n");
    }

    uart_puts(USART2, "\r\nDevices found: ");
    uart_putc(USART2, '0' + found);
    uart_puts(USART2, "\r\n");

    while (1) { __WFI(); }
}
