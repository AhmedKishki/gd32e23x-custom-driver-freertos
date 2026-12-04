CUSTOM_DRIVER := ../..
include $(CUSTOM_DRIVER)/scripts/gd32e23x.mk

SOURCES := main.c \
           $(CUSTOM_DRIVER)/peripherals/clock/clock.c \
           $(CUSTOM_DRIVER)/peripherals/gpio/gpio.c \
           $(wildcard $(CUSTOM_DRIVER)/standard-peripheral/cmsis/source/*.c) \
           $(wildcard $(CUSTOM_DRIVER)/standard-peripheral/source/*.c) \
           $(CUSTOM_DRIVER)/standard-peripheral/cmsis/gcc_startup/startup_gd32e23x.S \
           $(CUSTOM_DRIVER)/freertos-kernel/tasks.c \
           $(CUSTOM_DRIVER)/freertos-kernel/queue.c \
           $(CUSTOM_DRIVER)/freertos-kernel/list.c \
           $(CUSTOM_DRIVER)/freertos-kernel/portable/MemMang/heap_4.c \
           $(CUSTOM_DRIVER)/freertos-kernel/portable/GCC/ARM_CM23_NTZ/non_secure/port.c \
           $(CUSTOM_DRIVER)/freertos-kernel/portable/GCC/ARM_CM23_NTZ/non_secure/portasm.c

build/blinky.elf: $(SOURCES) product.h $(CUSTOM_DRIVER)/template/FreeRTOSConfig.h
	mkdir -p build
	$(CC) $(CFLAGS) -I. -I$(CUSTOM_DRIVER)/template $(LDFLAGS) $(SOURCES) -o $@
	$(SIZE) $@

flash: build/blinky.elf
	openocd -f $(CUSTOM_DRIVER)/scripts/openocd_stlink.cfg -c "program $< verify reset exit"

clean:
	rm -rf build

.PHONY: flash clean
