#include <stdint.h>
#include "rcc.h"
#include "gpio.h"
#include "uart.h"

/*
 * STM32F407G-DISC1 USART2 → ST-LINK VCP (USB-CDC on PC).
 * Pins (both need AF7):
 *   PA2 — USART2_TX
 *   PA3 — USART2_RX
 *
 * Connect with any serial terminal at 115200 8-N-1.
 * The example prints a banner, then echoes received characters.
 */

static void uart2_gpio_init(void)
{
    rcc_gpio_clk_enable(GPIOA);

    GPIO_Config_t tx = {
        .pin   = 2U,
        .mode  = GPIO_MODE_AF,
        .otype = GPIO_OTYPE_PP,
        .speed = GPIO_SPEED_HIGH,
        .pupd  = GPIO_PUPD_PU,   /* pull-up to keep line idle-high */
        .af    = 7U,             /* AF7 = USART1/2/3 on this pin   */
    };
    GPIO_Config_t rx = {
        .pin   = 3U,
        .mode  = GPIO_MODE_AF,
        .otype = GPIO_OTYPE_PP,
        .speed = GPIO_SPEED_HIGH,
        .pupd  = GPIO_PUPD_PU,
        .af    = 7U,
    };
    gpio_init(GPIOA, &tx);
    gpio_init(GPIOA, &rx);
}

int main(void)
{
    rcc_init_168mhz();

    uart2_gpio_init();
    uart_init(USART2, 115200U);

    uart_puts(USART2, "\r\nSTM32F407 bare-metal UART demo\r\n");
    uart_puts(USART2, "Type something — characters will be echoed:\r\n> ");

    while (1) {
        int c = uart_getc(USART2);
        if (c >= 0) {
            uart_putc(USART2, (char)c);
            if (c == '\r') {
                uart_puts(USART2, "\n> ");
            }
        }
    }
}
