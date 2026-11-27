# Toolchain and compiler flags for GD32E23x projects built on this library.
# A project Makefile sets CUSTOM_DRIVER to the library's path, then includes this file.

CC   := arm-none-eabi-gcc
SIZE := arm-none-eabi-size

CPU := -mcpu=cortex-m23 -mthumb

CFLAGS := $(CPU) -std=gnu11 -Wall -Og -g3 \
          -ffunction-sections -fdata-sections \
          -DGD32E230 -DCUSTOM_DRIVER_USE_FREERTOS \
          -I$(CUSTOM_DRIVER)/standard-peripheral/cmsis/include \
          -I$(CUSTOM_DRIVER)/standard-peripheral/include \
          $(addprefix -I,$(sort $(dir $(wildcard $(CUSTOM_DRIVER)/drivers/*/*.h $(CUSTOM_DRIVER)/drivers/device/*/*.h)))) \
          -I$(CUSTOM_DRIVER)/freertos-kernel/include \
          -I$(CUSTOM_DRIVER)/freertos-kernel/portable/GCC/ARM_CM23_NTZ/non_secure

LDFLAGS := -T $(CUSTOM_DRIVER)/scripts/gd32e230x8.ld \
           --specs=nano.specs --specs=nosys.specs \
           -Wl,--gc-sections -Wl,--print-memory-usage
