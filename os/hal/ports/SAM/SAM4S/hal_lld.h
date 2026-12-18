// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "nvic.h"

#define PLATFORM_NAME "Microchip SAM4S"
#define SAM_CPU_FREQ 120000000U
#define hal_lld_get_counter_value() (DWT->CYCCNT)
#define hal_lld_get_counter_frequency() SAM_CPU_FREQ
#define hal_lld_get_clock_point(point) SAM_CPU_FREQ
typedef uint32_t halrtcnt_t;
typedef uint32_t halclock_t;

void sam4s_clock_init(void);
void hal_lld_init(void);
