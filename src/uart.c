#include "uart.h"
#include "rcc.h"

/* ---- Ring buffer -------------------------------------------------------- */

#define RX_BUF_SIZE 128U   /* must be a power of 2 for mask-based wrap */

typedef struct {
    uint8_t           data[RX_BUF_SIZE];
    volatile uint16_t head;    /* written by ISR                  */
    uint16_t          tail;    /* read by application (main loop) */
} ring_buf_t;

/* One ring buffer per USART instance supported */
static ring_buf_t rx_buf_1;  /* USART1 */
static ring_buf_t rx_buf_2;  /* USART2 */
static ring_buf_t rx_buf_3;  /* USART3 */

static ring_buf_t *get_buf(USART_TypeDef *uart)
{
    if (uart == USART1) return &rx_buf_1;
    if (uart == USART2) return &rx_buf_2;
    return &rx_buf_3;
}

/* Common receive path called from all three ISRs */
static void rx_isr(USART_TypeDef *uart, ring_buf_t *buf)
{
    if (uart->SR & USART_SR_RXNE) {
        /*
         * Reading DR clears RXNE. Do this unconditionally even if the
         * buffer is full so the hardware FIFO drains and doesn't stay
         * asserted — a stuck RXNE would cause an interrupt storm.
         */
        uint8_t byte = (uint8_t)uart->DR;

        uint16_t next = (buf->head + 1U) & (RX_BUF_SIZE - 1U);
        if (next != buf->tail) {      /* buffer not full */
            buf->data[buf->head] = byte;
            buf->head = next;
        }
        /* else: byte is silently dropped (overrun condition) */
    }
}

/* ---- Peripheral ISRs --------------------------------------------------- */

void USART1_IRQHandler(void) { rx_isr(USART1, &rx_buf_1); }
void USART2_IRQHandler(void) { rx_isr(USART2, &rx_buf_2); }
void USART3_IRQHandler(void) { rx_isr(USART3, &rx_buf_3); }

/* ---- Clock helpers ----------------------------------------------------- */

/*
 * USART1 (0x40011000) and USART6 (0x40011400) are on APB2.
 * USART2-5 / UART4-5 (0x40004xxx-0x40005xxx) are on APB1.
 * APB2 base starts at 0x40010000.
 */
static uint32_t get_pclk(USART_TypeDef *uart)
{
    if ((uint32_t)uart >= 0x40010000U)
        return SystemCoreClock / 2U;   /* APB2 = SYSCLK / 2 = 84 MHz */
    return SystemCoreClock / 4U;       /* APB1 = SYSCLK / 4 = 42 MHz */
}

static void enable_usart_clock(USART_TypeDef *uart)
{
    if      (uart == USART1) { RCC->APB2ENR |= RCC_APB2ENR_USART1EN; (void)RCC->APB2ENR; }
    else if (uart == USART2) { RCC->APB1ENR |= RCC_APB1ENR_USART2EN; (void)RCC->APB1ENR; }
    else if (uart == USART3) { RCC->APB1ENR |= RCC_APB1ENR_USART3EN; (void)RCC->APB1ENR; }
    else if (uart == UART4)  { RCC->APB1ENR |= RCC_APB1ENR_UART4EN;  (void)RCC->APB1ENR; }
    else if (uart == UART5)  { RCC->APB1ENR |= RCC_APB1ENR_UART5EN;  (void)RCC->APB1ENR; }
    else if (uart == USART6) { RCC->APB2ENR |= RCC_APB2ENR_USART6EN; (void)RCC->APB2ENR; }
}

static IRQn_Type get_irqn(USART_TypeDef *uart)
{
    if (uart == USART1) return USART1_IRQn;
    if (uart == USART2) return USART2_IRQn;
    return USART3_IRQn;
}

/* ---- Public API --------------------------------------------------------- */

void uart_init(USART_TypeDef *uart, uint32_t baud)
{
    enable_usart_clock(uart);

    /*
     * BRR calculation (OVER8 = 0, 16× oversampling):
     *   USARTDIV = fPCLK / baud
     *   BRR[15:4] = integer part of USARTDIV   (mantissa)
     *   BRR[3:0]  = fractional part × 16        (fraction)
     *
     * The combined register value equals round(fPCLK / baud) exactly:
     *   mantissa << 4 | fraction  =  floor(fPCLK/baud) rounded by +baud/2
     *
     * Example: fPCLK=42 MHz, baud=115200 → BRR = (42e6+57600)/115200 = 365
     *   actual baud = 42e6/365 = 115,068 Hz  (0.11% error — within ±2% spec)
     */
    uint32_t pclk = get_pclk(uart);
    uart->BRR = (pclk + baud / 2U) / baud;

    /*
     * CR1 configuration:
     *   UE  — USART enable (must be set last per RM0090 §30.6.4 note)
     *   TE  — transmitter enable
     *   RE  — receiver enable
     *   RXNEIE — RXNE interrupt enable (drives the ring buffer ISR)
     *
     * Word length defaults to 8 bits (M=0). Parity disabled (PCE=0).
     * Stop bits default to 1 (CR2.STOP = 00). These are the 8-N-1 defaults.
     */
    uart->CR1 = USART_CR1_UE
              | USART_CR1_TE
              | USART_CR1_RE
              | USART_CR1_RXNEIE;

    /* Enable NVIC with mid-level priority (lower than time-critical ISRs) */
    IRQn_Type irqn = get_irqn(uart);
    NVIC_SetPriority(irqn, 8U);
    NVIC_EnableIRQ(irqn);
}

void uart_putc(USART_TypeDef *uart, char c)
{
    /*
     * TXE (Transmit Data Register Empty) goes high when DR has been
     * moved into the shift register and is ready for a new byte.
     * Polling here is simple and correct; for high-throughput use an
     * interrupt-driven TX ring buffer as well.
     */
    while (!(uart->SR & USART_SR_TXE))
        ;
    uart->DR = (uint8_t)c;
}

void uart_puts(USART_TypeDef *uart, const char *s)
{
    while (*s)
        uart_putc(uart, *s++);
}

int uart_getc(USART_TypeDef *uart)
{
    ring_buf_t *buf = get_buf(uart);
    if (buf->head == buf->tail)
        return -1;   /* empty */
    uint8_t byte = buf->data[buf->tail];
    buf->tail = (buf->tail + 1U) & (RX_BUF_SIZE - 1U);
    return byte;
}

int uart_available(USART_TypeDef *uart)
{
    ring_buf_t *buf = get_buf(uart);
    return (int)((buf->head - buf->tail) & (RX_BUF_SIZE - 1U));
}
