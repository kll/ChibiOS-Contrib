// SPDX-License-Identifier: Apache-2.0
#pragma once

#if HAL_USE_I2C || defined(__DOXYGEN__)

#ifndef SAM_I2C_USE_TWI0
#define SAM_I2C_USE_TWI0 FALSE
#endif

#ifndef SAM_I2C_USE_TWI1
#define SAM_I2C_USE_TWI1 FALSE
#endif

#ifndef SAM_I2C_TWI0_IRQ_PRIORITY
#define SAM_I2C_TWI0_IRQ_PRIORITY 8
#endif

#ifndef SAM_I2C_TWI1_IRQ_PRIORITY
#define SAM_I2C_TWI1_IRQ_PRIORITY 8
#endif

#if !SAM_I2C_USE_TWI0 && !SAM_I2C_USE_TWI1
#error "I2C driver activated but no TWI peripheral assigned"
#endif

#define I2C_SUPPORTS_SLAVE_MODE FALSE

typedef uint16_t i2caddr_t;
typedef uint32_t i2cflags_t;

typedef struct I2CDriver I2CDriver;

typedef struct hal_i2c_config {
  uint32_t clock;
} I2CConfig;

struct I2CDriver {
  i2cstate_t       state;
  const I2CConfig *config;
  i2cflags_t       errors;
#if I2C_USE_MUTUAL_EXCLUSION == TRUE
  mutex_t          mutex;
#endif
#if defined(I2C_DRIVER_EXT_FIELDS)
  I2C_DRIVER_EXT_FIELDS
#endif
  thread_reference_t thread;
  Twi               *twi;
  const uint8_t     *txbuf;
  size_t             txbytes;
  size_t             txidx;
  uint8_t           *rxbuf;
  size_t             rxbytes;
  size_t             rxidx;
};

#if SAM_I2C_USE_TWI0
extern I2CDriver I2CD1;
#endif

#if SAM_I2C_USE_TWI1
extern I2CDriver I2CD2;
#endif

#ifdef __cplusplus
extern "C" {
#endif
void i2c_lld_init(void);
void i2c_lld_start(I2CDriver *i2cp);
void i2c_lld_stop(I2CDriver *i2cp);
msg_t i2c_lld_master_receive_timeout(I2CDriver *i2cp, i2caddr_t addr,
                                     uint8_t *rxbuf, size_t rxbytes,
                                     sysinterval_t timeout);
msg_t i2c_lld_master_transmit_timeout(I2CDriver *i2cp, i2caddr_t addr,
                                      const uint8_t *txbuf, size_t txbytes,
                                      uint8_t *rxbuf, size_t rxbytes,
                                      sysinterval_t timeout);
#ifdef __cplusplus
}
#endif

#define i2c_lld_get_errors(i2cp) ((i2cp)->errors)

#endif /* HAL_USE_I2C */
