#include <stdint.h>
#include "rcc.h"
#include "gpio.h"
#include "systick.h"
#include "uart.h"
#include "adc.h"

/*
 * ADC1 continuous scan via DMA. Channels converted:
 *   [0] IN1  = PA1 (external analog input)
 *   [1] IN16 = internal temperature sensor
 *   [2] IN17 = internal Vrefint (~1.21 V, used to calibrate VDD)
 *
 * Results are printed via USART2 (PA2=TX, PA3=RX, 115200) every 500 ms.
 *
 * PA1 must be configured as analog input (MODER=11, no pull) before
 * adc_dma_init. Analog mode disables the digital Schmitt trigger, which
 * is important to prevent the input leakage current from distorting the
 * sampled voltage.
 */

static const uint8_t  channels[]  = { 1U, ADC_CH_TEMP, ADC_CH_VREFINT };
static       uint16_t adc_buf[3];   /* DMA writes here continuously */

static void analog_gpio_init(void)
{
    rcc_gpio_clk_enable(GPIOA);
    /* PA1: analog mode — no pull, no output driver, Schmitt trigger off */
    GPIO_Config_t pa1 = {
        .pin   = 1U,
        .mode  = GPIO_MODE_ANALOG,
        .otype = GPIO_OTYPE_PP,
        .speed = GPIO_SPEED_LOW,
        .pupd  = GPIO_PUPD_NONE,
        .af    = 0U,
    };
    gpio_init(GPIOA, &pa1);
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

static void print_uint32(USART_TypeDef *u, uint32_t v)
{
    char buf[12];
    int  i = 0;
    if (v == 0U) { uart_putc(u, '0'); return; }
    while (v) { buf[i++] = '0' + (int)(v % 10U); v /= 10U; }
    while (i--) uart_putc(u, buf[i]);
}

static void print_int32(USART_TypeDef *u, int32_t v)
{
    if (v < 0) { uart_putc(u, '-'); v = -v; }
    print_uint32(u, (uint32_t)v);
}

int main(void)
{
    rcc_init_168mhz();
    systick_init(1000U);

    analog_gpio_init();
    uart2_gpio_init();
    uart_init(USART2, 115200U);

    /* Start ADC1 continuous scan with DMA */
    adc_dma_init(channels, 3U, adc_buf);

    uart_puts(USART2, "\r\nADC1+DMA demo — printing every 500 ms\r\n");

    while (1) {
        systick_delay_ms(500U);

        uint16_t raw_pa1  = adc_get_value(0U);
        uint16_t raw_temp = adc_get_value(1U);
        uint16_t raw_vref = adc_get_value(2U);

        uint32_t mv_pa1  = adc_to_mv(raw_pa1);
        int32_t  temp_x10 = adc_temp_celsius_x10(raw_temp);
        uint32_t mv_vref = adc_to_mv(raw_vref);

        uart_puts(USART2, "PA1=");
        print_uint32(USART2, mv_pa1);
        uart_puts(USART2, " mV  Temp=");
        print_int32(USART2, temp_x10 / 10);
        uart_putc(USART2, '.');
        print_uint32(USART2, (uint32_t)(temp_x10 % 10));
        uart_puts(USART2, " C  Vref=");
        print_uint32(USART2, mv_vref);
        uart_puts(USART2, " mV\r\n");
    }
}
