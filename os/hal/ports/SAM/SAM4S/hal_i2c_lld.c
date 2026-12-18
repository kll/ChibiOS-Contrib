// SPDX-License-Identifier: Apache-2.0
#include "hal.h"

#if HAL_USE_I2C

#if SAM_I2C_USE_TWI0
I2CDriver I2CD1;
#endif

#if SAM_I2C_USE_TWI1
I2CDriver I2CD2;
#endif

static void twi_configure_hw(I2CDriver *i2cp) {
  Twi *twi = i2cp->twi;
  uint32_t clock = (i2cp->config && i2cp->config->clock) ? i2cp->config->clock : 400000U;
  uint32_t ckdiv = 0;
  uint32_t base = SAM_CPU_FREQ / (2U * clock);
  uint32_t div = (base > 4U) ? (base - 4U) : 1U;

  while (div > 255U && ckdiv < 7U) {
    ckdiv++;
    div = (div + 1U) >> 1;
  }
  if (div > 255U) {
    div = 255U;
  }
  if (div == 0U) {
    div = 1U;
  }

  twi->TWI_IDR = 0xFFFFFFFFU;
  twi->TWI_CR = TWI_CR_SWRST;
  (void)twi->TWI_SR;
  twi->TWI_CWGR = TWI_CWGR_CKDIV(ckdiv) | TWI_CWGR_CHDIV(div) | TWI_CWGR_CLDIV(div);
  twi->TWI_CR = TWI_CR_MSDIS | TWI_CR_SVDIS;
  twi->TWI_CR = TWI_CR_MSEN;
}

static void twi_serve_interrupt(I2CDriver *i2cp) {
  Twi *twi = i2cp->twi;
  uint32_t sr = twi->TWI_SR;
  uint32_t masked = sr & twi->TWI_IMR;

  if (masked == 0U) {
    return;
  }

  if (masked & TWI_SR_NACK) {
    i2cp->errors |= I2C_ACK_FAILURE;
    twi->TWI_IDR = TWI_IDR_TXRDY | TWI_IDR_RXRDY | TWI_IDR_NACK;
    if (sr & TWI_SR_TXCOMP) {
      twi->TWI_IDR = 0xFFFFFFFFU;
      _i2c_wakeup_error_isr(i2cp);
    } else {
      twi->TWI_IER = TWI_IER_TXCOMP;
    }
    return;
  }

  if (masked & TWI_SR_TXRDY) {
    if (i2cp->txidx < i2cp->txbytes) {
      twi->TWI_THR = i2cp->txbuf[i2cp->txidx++];
      if (i2cp->txidx >= i2cp->txbytes) {
        twi->TWI_CR = TWI_CR_STOP;
        twi->TWI_IDR = TWI_IDR_TXRDY;
        twi->TWI_IER = TWI_IER_TXCOMP;
      }
    } else {
      twi->TWI_IDR = TWI_IDR_TXRDY;
      twi->TWI_IER = TWI_IER_TXCOMP;
    }
    return;
  }

  if (masked & TWI_SR_RXRDY) {
    if (i2cp->rxidx < i2cp->rxbytes) {
      i2cp->rxbuf[i2cp->rxidx++] = (uint8_t)twi->TWI_RHR;
      if (i2cp->rxidx + 1U == i2cp->rxbytes) {
        twi->TWI_CR = TWI_CR_STOP;
      }
      if (i2cp->rxidx >= i2cp->rxbytes) {
        twi->TWI_IDR = TWI_IDR_RXRDY;
        twi->TWI_IER = TWI_IER_TXCOMP;
      }
    } else {
      (void)twi->TWI_RHR;
      twi->TWI_IDR = TWI_IDR_RXRDY;
      twi->TWI_IER = TWI_IER_TXCOMP;
    }
    return;
  }

  if (masked & TWI_SR_TXCOMP) {
    twi->TWI_IDR = 0xFFFFFFFFU;
    if (i2cp->errors != I2C_NO_ERROR) {
      _i2c_wakeup_error_isr(i2cp);
    } else {
      _i2c_wakeup_isr(i2cp);
    }
  }
}

#if SAM_I2C_USE_TWI0
OSAL_IRQ_HANDLER(Vector8C) {
  OSAL_IRQ_PROLOGUE();
  twi_serve_interrupt(&I2CD1);
  OSAL_IRQ_EPILOGUE();
}
#endif

#if SAM_I2C_USE_TWI1
OSAL_IRQ_HANDLER(Vector90) {
  OSAL_IRQ_PROLOGUE();
  twi_serve_interrupt(&I2CD2);
  OSAL_IRQ_EPILOGUE();
}
#endif

void i2c_lld_init(void) {
#if SAM_I2C_USE_TWI0
  i2cObjectInit(&I2CD1);
  I2CD1.thread = NULL;
  I2CD1.twi = TWI0;
#endif
#if SAM_I2C_USE_TWI1
  i2cObjectInit(&I2CD2);
  I2CD2.thread = NULL;
  I2CD2.twi = TWI1;
#endif
}

void i2c_lld_start(I2CDriver *i2cp) {
  if (i2cp->state == I2C_STOP) {
#if SAM_I2C_USE_TWI0
    if (i2cp == &I2CD1) {
      const uint32_t mask = (1U << 3) | (1U << 4);
      PMC->PMC_PCER0 = 1U << ID_PIOA;
      PIOA->PIO_ABCDSR[0] &= ~mask;
      PIOA->PIO_ABCDSR[1] &= ~mask;
      PIOA->PIO_PDR = mask;
      PMC->PMC_PCER0 = 1U << ID_TWI0;
      nvicEnableVector(TWI0_IRQn, SAM_I2C_TWI0_IRQ_PRIORITY);
    }
#endif
#if SAM_I2C_USE_TWI1
    if (i2cp == &I2CD2) {
      const uint32_t mask = (1U << 4) | (1U << 5);
      /* Release PB4/PB5 from JTAG TDI/TDO before selecting TWI1 (Peripheral A). */
      MATRIX->CCFG_SYSIO |= CCFG_SYSIO_SYSIO4 | CCFG_SYSIO_SYSIO5;
      PMC->PMC_PCER0 = 1U << ID_PIOB;
      PIOB->PIO_ABCDSR[0] &= ~mask;
      PIOB->PIO_ABCDSR[1] &= ~mask;
      PIOB->PIO_PDR = mask;
      PMC->PMC_PCER0 = 1U << ID_TWI1;
      nvicEnableVector(TWI1_IRQn, SAM_I2C_TWI1_IRQ_PRIORITY);
    }
#endif
  }
  twi_configure_hw(i2cp);
}

void i2c_lld_stop(I2CDriver *i2cp) {
  if (i2cp->state != I2C_STOP) {
    i2cp->twi->TWI_IDR = 0xFFFFFFFFU;
    i2cp->twi->TWI_CR = TWI_CR_MSDIS | TWI_CR_SVDIS;
#if SAM_I2C_USE_TWI0
    if (i2cp == &I2CD1) {
      nvicDisableVector(TWI0_IRQn);
      PMC->PMC_PCDR0 = 1U << ID_TWI0;
    }
#endif
#if SAM_I2C_USE_TWI1
    if (i2cp == &I2CD2) {
      nvicDisableVector(TWI1_IRQn);
      PMC->PMC_PCDR0 = 1U << ID_TWI1;
    }
#endif
  }
}

msg_t i2c_lld_master_transmit_timeout(I2CDriver *i2cp, i2caddr_t addr,
                                      const uint8_t *txbuf, size_t txbytes,
                                      uint8_t *rxbuf, size_t rxbytes,
                                      sysinterval_t timeout) {
  Twi *twi = i2cp->twi;
  msg_t msg;

  i2cp->errors = I2C_NO_ERROR;
  i2cp->txbuf = txbuf;
  i2cp->txbytes = txbytes;
  i2cp->txidx = 0U;
  i2cp->rxbuf = rxbuf;
  i2cp->rxbytes = rxbytes;
  i2cp->rxidx = 0U;

  /* Clear any stale status/RX bytes before starting. */
  twi->TWI_IDR = 0xFFFFFFFFU;
  if (twi->TWI_SR & TWI_SR_RXRDY) {
    (void)twi->TWI_RHR;
  }

  if (rxbytes > 0U) {
    if (txbytes > 3U) {
      i2cp->errors = I2C_BUS_ERROR;
      return MSG_RESET;
    }
    uint32_t iadr = 0U;
    for (size_t i = 0; i < txbytes; i++) {
      iadr = (iadr << 8) | txbuf[i];
    }
    twi->TWI_MMR = TWI_MMR_DADR(addr) | TWI_MMR_MREAD |
                   ((uint32_t)txbytes << TWI_MMR_IADRSZ_Pos);
    twi->TWI_IADR = iadr;
    twi->TWI_CR = (rxbytes == 1U) ? (TWI_CR_START | TWI_CR_STOP) : TWI_CR_START;
    twi->TWI_IER = TWI_IER_RXRDY | TWI_IER_NACK;
  } else if (txbytes > 0U) {
    twi->TWI_MMR = TWI_MMR_DADR(addr);
    twi->TWI_THR = txbuf[0];
    i2cp->txidx = 1U;
    if (txbytes == 1U) {
      twi->TWI_CR = TWI_CR_STOP;
      twi->TWI_IER = TWI_IER_TXCOMP | TWI_IER_NACK;
    } else {
      twi->TWI_IER = TWI_IER_TXRDY | TWI_IER_NACK;
    }
  } else {
    return MSG_OK;
  }

  msg = osalThreadSuspendTimeoutS(&i2cp->thread, timeout);
  if (msg == MSG_TIMEOUT) {
    i2cp->errors |= I2C_TIMEOUT;
    twi_configure_hw(i2cp);
  }
  return msg;
}

msg_t i2c_lld_master_receive_timeout(I2CDriver *i2cp, i2caddr_t addr,
                                     uint8_t *rxbuf, size_t rxbytes,
                                     sysinterval_t timeout) {
  return i2c_lld_master_transmit_timeout(i2cp, addr, NULL, 0U, rxbuf, rxbytes, timeout);
}

#endif /* HAL_USE_I2C */
