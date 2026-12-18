// SPDX-License-Identifier: Apache-2.0
#pragma once
#if PAL_USE_CALLBACKS || PAL_USE_WAIT
#error "SAM4S PAL does not implement pad events"
#endif
#define PAL_NEW_INIT
#define PAL_IOPORTS_WIDTH 32U
#define PAL_WHOLE_PORT UINT32_MAX
typedef Pio *ioportid_t;
typedef uint32_t ioportmask_t;
typedef uint32_t iopadid_t;
typedef uint32_t iomode_t;
typedef uintptr_t ioline_t;

#define GPIOA PIOA
#define GPIOB PIOB
#if defined(PIOC) && defined(SAM_USE_PIOC) && SAM_USE_PIOC
#define GPIOC PIOC
#endif
#define PAL_NOLINE 0U
#define PAL_LINE(port, pad) ((uintptr_t)(port) + (pad))
#define PAL_PORT(line) ((Pio *)((line) & ~31U))
#define PAL_PAD(line) ((line) & 31U)
#define pal_lld_readport(p) ((p)->PIO_PDSR)
#define pal_lld_readlatch(p) ((p)->PIO_ODSR)
#define pal_lld_setport(p, m) ((p)->PIO_SODR = (m))
#define pal_lld_clearport(p, m) ((p)->PIO_CODR = (m))
#define pal_lld_writeport(p, v) ((p)->PIO_ODSR = (v))
#define pal_lld_setgroupmode(p, m, off, mode) sam_set_mode(p, (m) << (off), mode)

void pal_lld_init(void);
void sam_set_mode(Pio *port, uint32_t mask, iomode_t mode);
