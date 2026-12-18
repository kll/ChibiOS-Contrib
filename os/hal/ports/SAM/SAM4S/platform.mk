SAM4S_PORT := $(CHIBIOS_CONTRIB)/os/hal/ports/SAM/SAM4S
PLATFORMSRC_CONTRIB := $(CHIBIOS)/os/hal/ports/common/ARMCMx/nvic.c \
                       $(addprefix $(SAM4S_PORT)/,hal_lld.c hal_pal_lld.c hal_st_lld.c hal_usb_lld.c hal_i2c_lld.c)
PLATFORMINC_CONTRIB := $(CHIBIOS)/os/hal/ports/common/ARMCMx $(SAM4S_PORT)
ALLCSRC += $(PLATFORMSRC_CONTRIB)
ALLINC += $(PLATFORMINC_CONTRIB)
