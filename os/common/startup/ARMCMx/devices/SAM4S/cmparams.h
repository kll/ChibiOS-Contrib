// SPDX-License-Identifier: Apache-2.0
#pragma once
#define CORTEX_MODEL 4
#define CORTEX_HAS_ST TRUE
#define CORTEX_HAS_FPU FALSE
#define CORTEX_PRIORITY_BITS 4
#define CORTEX_NUM_VECTORS 40

#ifndef _FROM_ASM_
#define DONT_USE_CMSIS_INIT
#ifdef __SAM4S8B__
#include "sam4s8b.h"
#else
#include "sam4s8c.h"
#endif
#endif
