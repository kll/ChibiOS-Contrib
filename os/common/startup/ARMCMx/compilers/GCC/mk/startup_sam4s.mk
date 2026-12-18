SAM4S_GCC := $(CHIBIOS)/os/common/startup/ARMCMx/compilers/GCC
STARTUPSRC := $(SAM4S_GCC)/crt1.c
STARTUPASM := $(SAM4S_GCC)/crt0_v7m.S $(SAM4S_GCC)/vectors.S
STARTUPLD := $(SAM4S_GCC)/ld
STARTUPLD_CONTRIB := $(CHIBIOS_CONTRIB)/os/common/startup/ARMCMx/compilers/GCC/ld
STARTUPINC := $(CHIBIOS_CONTRIB)/os/common/startup/ARMCMx/devices/SAM4S \
              $(CHIBIOS)/os/common/ext/ARM/CMSIS/Core/Include \
              $(CHIBIOS_CONTRIB)/os/common/ext/CMSIS/SAM4S
ALLXASMSRC += $(STARTUPASM)
ALLCSRC += $(STARTUPSRC)
ALLINC += $(STARTUPINC)
