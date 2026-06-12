#ifndef UART_H
#define UART_H

#include <stdint.h>
#include "stm32f4xx.h"

/*
 * Supported instances: USART1, USART2, USART3 only.
 * UART4, UART5, and USART6 are not supported — each requires its own
 * ring buffer and ISR mapping; extend uart.c explicitly if needed.
 * Passing an unsupported instance is a no-op (uart_init returns immediately).
 *
 * The caller must configure TX/RX GPIO pins as alternate function
 * (AF7 for USART1/2/3) before calling this.
 *
 * OVER8 = 0 (16× oversampling).
 * BRR is computed as round(fPCLK / baud):
 *   fPCLK for USART1 = APB2 = 84 MHz
 *   fPCLK for USART2/3 = APB1 = 42 MHz
 *
 * RX interrupts are enabled; TX uses polling (blocking putc/puts).
 */
void uart_init(USART_TypeDef *uart, uint32_t baud);

/* Blocking transmit — waits for TXE before writing each byte. */
void uart_putc(USART_TypeDef *uart, char c);
void uart_puts(USART_TypeDef *uart, const char *s);

/*
 * Non-blocking receive from the interrupt-driven ring buffer.
 * uart_getc returns the next byte or -1 if the buffer is empty.
 * uart_available returns the number of bytes waiting in the buffer.
 */
int  uart_getc(USART_TypeDef *uart);
int  uart_available(USART_TypeDef *uart);

#endif /* UART_H */
