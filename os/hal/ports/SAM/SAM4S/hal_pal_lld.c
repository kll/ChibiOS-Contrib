// SPDX-License-Identifier: Apache-2.0
#include "hal.h"

#if HAL_USE_PAL
void pal_lld_init(void) {
  PMC->PMC_PCER0 = (1U << ID_PIOA) | (1U << ID_PIOB);
  PIOA->PIO_OWER = PIOB->PIO_OWER = PAL_WHOLE_PORT;
#if defined(PIOC) && defined(SAM_USE_PIOC) && SAM_USE_PIOC
  PMC->PMC_PCER0 = 1U << ID_PIOC;
  PIOC->PIO_OWER = PAL_WHOLE_PORT;
#endif
}

void sam_set_mode(Pio *port, uint32_t mask, iomode_t mode) {
  port->PIO_PUDR = mask;
  port->PIO_PPDDR = mask;
  if (mode == PAL_MODE_INPUT_PULLUP) {
    port->PIO_PUER = mask;
  } else if (mode == PAL_MODE_INPUT_PULLDOWN) {
    port->PIO_PPDER = mask;
  }
  if (mode == PAL_MODE_OUTPUT_OPENDRAIN) {
    port->PIO_MDER = mask;
  } else {
    port->PIO_MDDR = mask;
  }
  if (mode == PAL_MODE_OUTPUT_OPENDRAIN || mode == PAL_MODE_OUTPUT_PUSHPULL) {
    port->PIO_OER = mask;
  } else {
    port->PIO_ODR = mask;
  }
  port->PIO_PER = mask;
}
#endif
