// SPDX-License-Identifier: Apache-2.0
#include "hal.h"

static void wait_pmc(uint32_t mask) {
  while ((PMC->PMC_SR & mask) != mask) {}
}

/* First CRT hook, before QMK's early-init wrapper uses the new stack. */
void __cpu_init(void) {
  /* The Kiibohd loader can leave a running tick, MPU and PLLs. */
  SysTick->CTRL = 0;
  SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk | SCB_ICSR_PENDSVCLR_Msk;
  __DMB();
  MPU->CTRL = 0;
  __DSB();
  __ISB();
}

void sam4s_clock_init(void) {
  WDT->WDT_MR = WDT_MR_WDDIS;
  RSTC->RSTC_MR = RSTC_MR_KEY_PASSWD | RSTC_MR_URSTEN;
  EFC0->EEFC_FMR = EEFC_FMR_FWS(5) | EEFC_FMR_CLOE;
  PMC->PMC_MCKR &= ~PMC_MCKR_CSS_Msk;
  wait_pmc(PMC_SR_MCKRDY);

  /* The loader can already be running from the crystal. Stop both PLLs
     while on slow clock, without switching MAINCK back to the RC source. */
  PMC->CKGR_PLLAR = CKGR_PLLAR_ONE;
  PMC->CKGR_PLLBR = 0;
  while (PMC->PMC_SR & (PMC_SR_LOCKA | PMC_SR_LOCKB)) {}

  const uint32_t mor = CKGR_MOR_KEY_PASSWD | CKGR_MOR_MOSCXTST(255) |
                       CKGR_MOR_MOSCRCEN | CKGR_MOR_MOSCXTEN;
  PMC->CKGR_MOR = mor | (PMC->CKGR_MOR & CKGR_MOR_MOSCSEL);
  wait_pmc(PMC_SR_MOSCXTS);
  PMC->CKGR_MOR = mor | CKGR_MOR_MOSCSEL;
  wait_pmc(PMC_SR_MOSCSELS);

  /* 12 MHz crystal, PLLA 240 MHz, PLLB 96 MHz. */
  PMC->CKGR_PLLAR = CKGR_PLLAR_ONE | CKGR_PLLAR_MULA(19) |
                    CKGR_PLLAR_DIVA(1) | CKGR_PLLAR_PLLACOUNT(63);
  wait_pmc(PMC_SR_LOCKA);
  PMC->CKGR_PLLBR = CKGR_PLLBR_MULB(15) | CKGR_PLLBR_DIVB(2) |
                    CKGR_PLLBR_PLLBCOUNT(63);
  wait_pmc(PMC_SR_LOCKB);
  PMC->PMC_MCKR = PMC_MCKR_PRES_CLK_2;
  wait_pmc(PMC_SR_MCKRDY);
  PMC->PMC_MCKR = PMC_MCKR_PRES_CLK_2 | PMC_MCKR_CSS_PLLA_CLK;
  wait_pmc(PMC_SR_MCKRDY);
  PMC->PMC_USB = PMC_USB_USBS | PMC_USB_USBDIV(1);
}

void hal_lld_init(void) {
  nvicInit();
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}
