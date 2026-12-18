// SPDX-License-Identifier: Apache-2.0
#include "hal.h"

#if HAL_USE_USB
#ifndef SAM_USB_IRQ_PRIORITY
#define SAM_USB_IRQ_PRIORITY 6
#endif
#if !OSAL_IRQ_IS_VALID_PRIORITY(SAM_USB_IRQ_PRIORITY)
#error "Invalid SAM4S USB IRQ priority"
#endif

USBDriver USBD1;
static USBInEndpointState ep0in;
static USBOutEndpointState ep0out;
static const USBEndpointConfig ep0 = {
  .ep_mode = USB_EP_MODE_TYPE_CTRL, .setup_cb = _usb_ep0setup,
  .in_cb = _usb_ep0in, .out_cb = _usb_ep0out,
  .in_maxsize = 64, .out_maxsize = 64,
  .in_state = &ep0in, .out_state = &ep0out
};
static bool setup_pending;
static uint8_t suspended_in;
/* Inspect over SWD. A reasserted event can also exhaust the readback loop. */
static volatile uint32_t csr_readback_timeouts;
static uint8_t bank[USB_MAX_ENDPOINTS + 1];

#define RX_BANKS (UDP_CSR_RX_DATA_BK0 | UDP_CSR_RX_DATA_BK1)
#define CSR_EVENTS (RX_BANKS | UDP_CSR_TXCOMP | UDP_CSR_RXSETUP | UDP_CSR_STALLSENT)
#define RESUME (UDP_ISR_WAKEUP | UDP_ISR_RXRSM | UDP_ISR_EXTRSM)
#define BUS_EVENTS (RESUME | UDP_ISR_RXSUSP | UDP_ISR_SOFINT)
#define ALL_MASKABLE (BUS_EVENTS | 0xFFU)

/* Status bits are write-zero-to-clear. Preserve events arriving between
   the read and write and wait for the UDP clock domain to catch up. */
static void csr(usbep_t ep, uint32_t set, uint32_t clear) {
  UDP->UDP_CSR[ep] = (UDP->UDP_CSR[ep] | CSR_EVENTS | set) & ~clear;
  /* A new packet can reassert a W0C bit before readback. Never ACK it
     twice or wait indefinitely. A pending event will retrigger the IRQ. */
  for (unsigned i = 0; i < 32; ++i) {
    uint32_t status = UDP->UDP_CSR[ep];
    if ((status & (set | clear)) == set || (UDP->UDP_ISR & UDP_ISR_ENDBUSRES) ||
        ((set & UDP_CSR_TXPKTRDY) && (status & (UDP_CSR_TXCOMP | UDP_CSR_RXSETUP)))) {
      return;
    }
  }
  ++csr_readback_timeouts;
}

static void reset_fifo(usbep_t ep) {
  UDP->UDP_RST_EP = 1U << ep;
  for (unsigned i = 0; i < 32; ++i) {
    if (UDP->UDP_RST_EP & (1U << ep)) {
      break;
    }
  }
  UDP->UDP_RST_EP = 0;
  suspended_in &= ~(1U << ep);
  bank[ep] = UDP_CSR_RX_DATA_BK0;
}

void usb_lld_init(void) {
  usbObjectInit(&USBD1);
  /* QMK disconnects the bus before usbStart(). */
  PMC->PMC_PCER1 = 1U << (ID_UDP - 32);
  PMC->PMC_SCER = PMC_SCER_UDP;
  UDP->UDP_TXVC = UDP_TXVC_TXVDIS;
}

void usb_lld_start(USBDriver *usbp) {
  (void)usbp;
  UDP->UDP_IDR = ALL_MASKABLE;
  UDP->UDP_ICR = BUS_EVENTS | UDP_ICR_ENDBUSRES;
  /* ENDBUSRES is always enabled. Bit 12 is reserved in IER and IDR. */
  nvicEnableVector(UDP_IRQn, SAM_USB_IRQ_PRIORITY);
}

void usb_lld_stop(USBDriver *usbp) {
  nvicDisableVector(UDP_IRQn);
  UDP->UDP_IDR = ALL_MASKABLE;
  usb_lld_disconnect_bus(usbp);
  (void)usbp;
}

void usb_lld_reset(USBDriver *usbp) {
  UDP->UDP_IDR = ALL_MASKABLE;
  UDP->UDP_GLB_STAT = 0;
  UDP->UDP_FADDR = UDP_FADDR_FEN;
  setup_pending = false;
  suspended_in = 0;
  usbp->epc[0] = &ep0;
  usb_lld_init_endpoint(usbp, 0);
  UDP->UDP_IER = UDP_IER_RXSUSP |
                 (usbp->config->sof_cb ? UDP_ISR_SOFINT : 0);
}

void usb_lld_wakeup_host(USBDriver *usbp) {
  /* DEVICE_REMOTE_WAKEUP must have been enabled by the host. */
  if (usbp->status & 2U) {
    /* SAM4S 39.7.2 requires RMWUPE before the rising edge of ESR. */
    UDP->UDP_GLB_STAT |= UDP_GLB_STAT_RMWUPE;
    UDP->UDP_GLB_STAT |= UDP_GLB_STAT_ESR;
    UDP->UDP_GLB_STAT &= ~UDP_GLB_STAT_ESR;
  }
}

void usb_lld_set_address(USBDriver *usbp) {
  UDP->UDP_FADDR = UDP_FADDR_FEN | UDP_FADDR_FADD(usbp->address);
  UDP->UDP_GLB_STAT = usbp->address ? UDP_GLB_STAT_FADDEN : 0;
}

void usb_lld_init_endpoint(USBDriver *usbp, usbep_t ep) {
  const USBEndpointConfig *cfg = usbp->epc[ep];
  uint32_t type = cfg->ep_mode & USB_EP_MODE_TYPE;
  if (ep != 0) {
    osalDbgAssert(!cfg->in_state || !cfg->out_state, "unidirectional UDP endpoint");
    if (cfg->in_state) {
      type |= 4U;
    }
    UDP->UDP_GLB_STAT |= UDP_GLB_STAT_CONFG;
  }
  csr(ep, 0, UDP_CSR_EPEDS | UDP_CSR_EPTYPE_Msk | UDP_CSR_DIR |
             UDP_CSR_FORCESTALL | UDP_CSR_TXPKTRDY);
  reset_fifo(ep);
  csr(ep, 0, CSR_EVENTS);
  csr(ep, UDP_CSR_EPEDS | (type << UDP_CSR_EPTYPE_Pos), 0);
  UDP->UDP_IER = 1U << ep;
}

void usb_lld_disable_endpoints(USBDriver *usbp) {
  (void)usbp;
  UDP->UDP_IDR = 0xFEU;
  UDP->UDP_GLB_STAT &= ~UDP_GLB_STAT_CONFG;
  for (usbep_t ep = 1; ep <= USB_MAX_ENDPOINTS; ep++) {
    csr(ep, 0, UDP_CSR_EPEDS);
    reset_fifo(ep);
  }
}

static usbepstatus_t status_ep(USBDriver *usbp, usbep_t ep, bool in) {
  if (ep > USB_MAX_ENDPOINTS || !usbp->epc[ep] ||
      (in ? !usbp->epc[ep]->in_state : !usbp->epc[ep]->out_state)) {
    return EP_STATUS_DISABLED;
  }
  return (UDP->UDP_CSR[ep] & UDP_CSR_FORCESTALL) ? EP_STATUS_STALLED : EP_STATUS_ACTIVE;
}

usbepstatus_t usb_lld_get_status_in(USBDriver *u, usbep_t ep) {
  return status_ep(u, ep, true);
}
usbepstatus_t usb_lld_get_status_out(USBDriver *u, usbep_t ep) {
  return status_ep(u, ep, false);
}

void usb_lld_read_setup(USBDriver *u, usbep_t ep, uint8_t *buf) {
  (void)u;
  for (unsigned i = 0; i < 8; i++) {
    buf[i] = UDP->UDP_FDR[ep];
  }
  /* Read the single-bank FIFO before touching the previous transfer.
     Keep RXSETUP asserted until the request is accepted or stalled. */
  setup_pending = true;
  csr(ep, 0, UDP_CSR_FORCESTALL | UDP_CSR_TXPKTRDY);
  csr(ep, 0, UDP_CSR_STALLSENT | UDP_CSR_TXCOMP | RX_BANKS);
  if (buf[0] & 0x80U) {
    csr(ep, UDP_CSR_DIR, 0);
  } else {
    csr(ep, 0, UDP_CSR_DIR);
  }
}

static void accept_setup(usbep_t ep) {
  if (ep == 0 && setup_pending) {
    setup_pending = false;
    csr(0, 0, UDP_CSR_RXSETUP);
  }
}

void usb_lld_start_out(USBDriver *u, usbep_t ep) {
  (void)u;
  accept_setup(ep);
  UDP->UDP_IER = 1U << ep;
}

void usb_lld_start_in(USBDriver *u, usbep_t ep) {
  const USBEndpointConfig *cfg = u->epc[ep];
  USBInEndpointState *s = cfg->in_state;
  if (suspended_in & (1U << ep)) {
    /* The previous packet still owns the FIFO. Its TXCOMP starts this one. */
    return;
  }
  accept_setup(ep);
  if (ep == 0 && (UDP->UDP_CSR[0] & (UDP_CSR_RXSETUP | RX_BANKS))) {
    /* A new setup or early OUT status owns the FIFO now. */
    return;
  }
  /* One outstanding IN packet, including ZLPs. UDP switches banks itself. */
  size_t n = s->txsize - s->txcnt;
  if (n > cfg->in_maxsize) {
    n = cfg->in_maxsize;
  }
  for (size_t i = 0; i < n; i++) {
    UDP->UDP_FDR[ep] = s->txbuf[s->txcnt++];
  }
  csr(ep, UDP_CSR_TXPKTRDY, 0);
}

void usb_lld_stall_in(USBDriver *u, usbep_t ep) {
  if (ep <= USB_MAX_ENDPOINTS && u->epc[ep]) {
    csr(ep, UDP_CSR_FORCESTALL, 0);
    accept_setup(ep);
  }
}
void usb_lld_stall_out(USBDriver *u, usbep_t ep) {
  usb_lld_stall_in(u, ep);
}
void usb_lld_clear_in(USBDriver *u, usbep_t ep) {
  if (ep <= USB_MAX_ENDPOINTS && u->epc[ep]) {
    csr(ep, 0, UDP_CSR_FORCESTALL | UDP_CSR_TXPKTRDY);
    reset_fifo(ep);
    csr(ep, 0, UDP_CSR_STALLSENT | UDP_CSR_TXCOMP | RX_BANKS);
    /* Keep a queued transfer live after resetting its data toggle. */
    if (u->transmitting & (1U << ep)) {
      USBInEndpointState *s = u->epc[ep]->in_state;
      if (s->txcnt != 0) {
        size_t packet = u->epc[ep]->in_maxsize;
        s->txcnt -= 1U + (s->txcnt - 1U) % packet;
      }
      usb_lld_start_in(u, ep);
    }
  }
}
void usb_lld_clear_out(USBDriver *u, usbep_t ep) {
  usb_lld_clear_in(u, ep);
}

static void endpoint_irq(USBDriver *u, usbep_t ep) {
  uint32_t flags = UDP->UDP_CSR[ep];
  const USBEndpointConfig *cfg = u->epc[ep];
  if (!cfg) {
    UDP->UDP_IDR = 1U << ep;
    return;
  }
  if (ep == 0 && (flags & UDP_CSR_RXSETUP)) {
    /* Retire an ACKed status ZLP before overwriting the old setup and
       its completion callback (SET_ADDRESS, HID LED SET_REPORT). */
    if ((flags & UDP_CSR_TXCOMP) && u->ep0state == USB_EP0_IN_SENDING_STS) {
      csr(0, 0, UDP_CSR_TXCOMP);
      _usb_isr_invoke_in_cb(u, ep);
    }
    if (((flags & UDP_CSR_RXBYTECNT_Msk) >> UDP_CSR_RXBYTECNT_Pos) != 8U) {
      setup_pending = true;
      usb_lld_stall_in(u, 0);
      return;
    }
    _usb_isr_invoke_setup_cb(u, ep);
    return;
  }
  if (flags & UDP_CSR_STALLSENT) {
    csr(ep, 0, UDP_CSR_STALLSENT);
  }
  if (ep == 0 && (flags & RX_BANKS) && !(flags & UDP_CSR_RXBYTECNT_Msk) &&
      (u->ep0state == USB_EP0_IN_TX || u->ep0state == USB_EP0_IN_WAITING_TX0)) {
    /* The host may terminate a descriptor read at a packet boundary. */
    if (flags & UDP_CSR_TXPKTRDY) {
      csr(0, 0, UDP_CSR_TXPKTRDY);
      reset_fifo(0);
    }
    csr(0, 0, UDP_CSR_TXCOMP | (flags & RX_BANKS));
    u->transmitting &= ~1U;
    u->ep0state = USB_EP0_OUT_WAITING_STS;
    ep0out.rxcnt = 0;
    _usb_isr_invoke_out_cb(u, ep);
    return;
  }
  if (flags & UDP_CSR_TXCOMP) {
    csr(ep, 0, UDP_CSR_TXCOMP);
    if (suspended_in & (1U << ep)) {
      /* ChibiOS discarded the old transfer. Never complete a new one
         (including a ZLP) on the old packet's acknowledgement. */
      suspended_in &= ~(1U << ep);
      if (u->transmitting & (1U << ep)) {
        usb_lld_start_in(u, ep);
      }
      return;
    }
    if (u->transmitting & (1U << ep)) {
      if (cfg->in_state->txcnt < cfg->in_state->txsize) {
        usb_lld_start_in(u, ep);
      } else {
        _usb_isr_invoke_in_cb(u, ep);
      }
    }
    return;
  }
  if (flags & RX_BANKS) {
    if (!(u->receiving & (1U << ep))) {
      if (ep == 0) {
        csr(ep, 0, flags & RX_BANKS);
      } else {
        UDP->UDP_IDR = 1U << ep;
      }
      return;
    }
    USBOutEndpointState *s = cfg->out_state;
    size_t n = (flags & UDP_CSR_RXBYTECNT_Msk) >> UDP_CSR_RXBYTECNT_Pos;
    for (size_t i = 0; i < n; i++) {
      uint8_t byte = UDP->UDP_FDR[ep];
      if (s->rxcnt < s->rxsize) {
        s->rxbuf[s->rxcnt++] = byte;
      }
    }
    uint32_t ack = (flags & bank[ep]) ? bank[ep] : (flags & RX_BANKS);
    csr(ep, 0, ack);
    bank[ep] = ack ^ RX_BANKS;
    if (n < cfg->out_maxsize || s->rxcnt == s->rxsize) {
      _usb_isr_invoke_out_cb(u, ep);
    }
  }
}

static void suspend_endpoints(USBDriver *u) {
  /* Cancelling IN data requires a FIFO reset (SAM4S 39.6.2.5), which
     resets DTGLE. Keep the single queued non-control packet in hardware
     instead. It is already copied, so QMK can release its source buffer. */
  for (usbep_t ep = 0; ep <= USB_MAX_ENDPOINTS; ++ep) {
    if (!u->epc[ep]) {
      continue;
    }
    uint32_t flags = UDP->UDP_CSR[ep];
    if (flags & UDP_CSR_TXPKTRDY) {
      if (ep != 0) {
        suspended_in |= 1U << ep;
        continue;
      }
      csr(0, 0, UDP_CSR_TXPKTRDY);
      reset_fifo(0);
    }
    if (flags & UDP_CSR_TXCOMP) {
      suspended_in &= ~(1U << ep);
      csr(ep, 0, UDP_CSR_TXCOMP);
    }
    for (unsigned i = 0; i < 2 && (flags & RX_BANKS); ++i) {
      uint32_t ack = (flags & bank[ep]) ? bank[ep] : (flags & RX_BANKS);
      csr(ep, 0, ack);
      bank[ep] = ack ^ RX_BANKS;
      flags &= ~ack;
    }
  }
}

OSAL_IRQ_HANDLER(VectorC8) {
  OSAL_IRQ_PROLOGUE();
  USBDriver *u = &USBD1;
  uint32_t flags = UDP->UDP_ISR & (UDP->UDP_IMR | UDP_ISR_ENDBUSRES);
  if (flags & UDP_ISR_ENDBUSRES) {
    UDP->UDP_ICR = BUS_EVENTS | UDP_ICR_ENDBUSRES;
    _usb_reset(u);
  } else {
    for (usbep_t ep = 0; ep <= USB_MAX_ENDPOINTS; ep++) {
      if (flags & (1U << ep)) {
        endpoint_irq(u, ep);
      }
    }
    if (flags & UDP_ISR_RXSUSP) {
      UDP->UDP_IDR = UDP_ISR_RXSUSP;
      UDP->UDP_ICR = UDP_ISR_RXSUSP | RESUME;
      UDP->UDP_IER = RESUME;
      suspend_endpoints(u);
      _usb_suspend(u);
    }
    if (flags & RESUME) {
      UDP->UDP_IDR = RESUME;
      UDP->UDP_ICR = RESUME | UDP_ISR_RXSUSP;
      UDP->UDP_IER = UDP_ISR_RXSUSP;
      UDP->UDP_GLB_STAT &= ~UDP_GLB_STAT_RMWUPE;
      _usb_wakeup(u);
    }
    if (flags & UDP_ISR_SOFINT) {
      UDP->UDP_ICR = UDP_ISR_SOFINT;
      _usb_isr_invoke_sof_cb(u);
    }
  }
  OSAL_IRQ_EPILOGUE();
}
#endif
