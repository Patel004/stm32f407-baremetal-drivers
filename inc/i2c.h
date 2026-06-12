#ifndef I2C_H
#define I2C_H

#include <stdint.h>
#include "stm32f4xx.h"

typedef enum {
    I2C_SPEED_STANDARD = 100000U,   /* 100 kHz (Sm)  */
    I2C_SPEED_FAST     = 400000U,   /* 400 kHz (Fm)  */
} I2C_Speed_t;

/*
 * Initialize an I2C peripheral.
 * The caller must configure SDA/SCL GPIO pins as open-drain alternate
 * function with pull-ups before calling i2c_init.
 *
 * For I2C1: SCL=PB6 (AF4), SDA=PB9 (AF4).
 *
 * APB1 clock (42 MHz) is used for I2C1/2/3.
 *
 * CCR formula (Sm, duty=50%):  CCR = fAPB1 / (2 × speed)
 * TRISE formula (Sm):          TRISE = fAPB1_MHz × max_rise_ns / 1000 + 1
 *                                     = 42 × 1000 / 1000 + 1 = 43
 *
 * CCR formula (Fm, DUTY=0 2:1): CCR = fAPB1 / (3 × speed)
 * TRISE formula (Fm):            TRISE = fAPB1_MHz × 300 / 1000 + 1 = 14
 */
void i2c_init(I2C_TypeDef *i2c, I2C_Speed_t speed);

/*
 * Send bytes from buf[] to the 7-bit device address.
 * Returns 0 on success, non-zero on NACK or bus error.
 */
int i2c_master_write(I2C_TypeDef *i2c, uint8_t addr7, const uint8_t *buf, uint8_t len);

/*
 * Receive len bytes from the 7-bit device address into buf[].
 * Returns 0 on success, non-zero on NACK or bus error.
 */
int i2c_master_read(I2C_TypeDef *i2c, uint8_t addr7, uint8_t *buf, uint8_t len);

/*
 * Combined write-then-read (register read).
 * Writes reg_addr, issues a repeated-start, then reads len bytes.
 */
int i2c_mem_read(I2C_TypeDef *i2c, uint8_t addr7, uint8_t reg_addr,
                 uint8_t *buf, uint8_t len);

#endif /* I2C_H */
