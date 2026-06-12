#ifndef UART_H
#define UART_H

#include <stdint.h>
#include "stm32f4xx.h"

/*
 * Initialize a USART peripheral at the requested baud rate.
 * The caller must configure TX/RX GPIO pins as alternate function
 * (AF7 for USART1/2/3, AF8 for UART4/5/USART6) before calling this.
 *
 * OVER8 = 0 (16× oversampling).
 * BRR is computed as round(fPCLK / baud):
 *   fPCLK for USART1/6 = APB2 = 84 MHz
 *   fPCLK for USART2/3/UART4/5 = APB1 = 42 MHz
 * The driver derives fPCLK from the USART base address automatically.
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
