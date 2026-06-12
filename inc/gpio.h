#ifndef GPIO_H
#define GPIO_H

#include <stdint.h>
#include "stm32f4xx.h"

/*
 * Each field maps directly to the corresponding register bit field.
 * Using named enums (rather than raw integers) makes call sites
 * self-documenting and catches wrong-type arguments at compile time.
 */

typedef enum {
    GPIO_MODE_INPUT  = 0,   /* MODER[2n+1:2n] = 00 */
    GPIO_MODE_OUTPUT = 1,   /* MODER[2n+1:2n] = 01 */
    GPIO_MODE_AF     = 2,   /* MODER[2n+1:2n] = 10 */
    GPIO_MODE_ANALOG = 3,   /* MODER[2n+1:2n] = 11 */
} GPIO_Mode_t;

typedef enum {
    GPIO_OTYPE_PP = 0,      /* OTYPER[n] = 0 — push-pull  */
    GPIO_OTYPE_OD = 1,      /* OTYPER[n] = 1 — open-drain */
} GPIO_OType_t;

typedef enum {
    GPIO_SPEED_LOW    = 0,  /* OSPEEDR[2n+1:2n] = 00 —   ~2 MHz  */
    GPIO_SPEED_MEDIUM = 1,  /* OSPEEDR[2n+1:2n] = 01 —  ~25 MHz  */
    GPIO_SPEED_HIGH   = 2,  /* OSPEEDR[2n+1:2n] = 10 —  ~50 MHz  */
    GPIO_SPEED_VHIGH  = 3,  /* OSPEEDR[2n+1:2n] = 11 — ~100 MHz  */
} GPIO_Speed_t;

typedef enum {
    GPIO_PUPD_NONE = 0,     /* PUPDR[2n+1:2n] = 00 — floating    */
    GPIO_PUPD_PU   = 1,     /* PUPDR[2n+1:2n] = 01 — pull-up     */
    GPIO_PUPD_PD   = 2,     /* PUPDR[2n+1:2n] = 10 — pull-down   */
} GPIO_PuPd_t;

typedef struct {
    uint8_t      pin;       /* Pin number 0–15                          */
    GPIO_Mode_t  mode;
    GPIO_OType_t otype;
    GPIO_Speed_t speed;
    GPIO_PuPd_t  pupd;
    uint8_t      af;        /* Alternate function 0–15 (AF mode only)   */
} GPIO_Config_t;

/*
 * Apply a complete pin configuration in one call.
 * All five register fields (MODER, OTYPER, OSPEEDR, PUPDR, AFR) are
 * written with read-modify-write to leave neighbouring pins untouched.
 */
void    gpio_init(GPIO_TypeDef *port, const GPIO_Config_t *cfg);

/* Read the input state of a single pin (0 or 1). */
uint8_t gpio_read_pin(GPIO_TypeDef *port, uint8_t pin);

/*
 * Drive a pin high (val != 0) or low (val == 0).
 * Uses the Bit Set/Reset Register (BSRR) for an atomic, single-write
 * operation that is safe to call from interrupt context without masking.
 *   BSRR[15:0]  — set the corresponding output bit
 *   BSRR[31:16] — reset the corresponding output bit
 */
void    gpio_write_pin(GPIO_TypeDef *port, uint8_t pin, uint8_t val);

/* Toggle a pin's output state. */
void    gpio_toggle_pin(GPIO_TypeDef *port, uint8_t pin);

#endif /* GPIO_H */
