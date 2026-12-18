// SPDX-License-Identifier: Apache-2.0
#include "hal.h"

#if OSAL_ST_MODE == OSAL_ST_MODE_PERIODIC
#ifndef SAM_ST_IRQ_PRIORITY
#define SAM_ST_IRQ_PRIORITY 8
#endif
#if !OSAL_IRQ_IS_VALID_PRIORITY(SAM_ST_IRQ_PRIORITY)
#error "Invalid SAM4S ST IRQ priority"
#endif

OSAL_IRQ_HANDLER(SysTick_Handler) {
  OSAL_IRQ_PROLOGUE();
  osalSysLockFromISR();
  osalOsTimerHandlerI();
  osalSysUnlockFromISR();
  OSAL_IRQ_EPILOGUE();
}

void st_lld_init(void) {
  nvicSetSystemHandlerPriority(HANDLER_SYSTICK, SAM_ST_IRQ_PRIORITY);
  SysTick->LOAD = SAM_CPU_FREQ / OSAL_ST_FREQUENCY - 1U;
  SysTick->VAL = 0;
  SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk |
                  SysTick_CTRL_ENABLE_Msk;
}
#elif OSAL_ST_MODE != OSAL_ST_MODE_NONE
#error "SAM4S requires periodic SysTick"
#endif
