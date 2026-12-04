# gd32e23x-custom-driver-freertos

GD32E23x drivers for FreeRTOS firmware.

## Layout

```text
custom_driver/
├── README.md
├── LICENSE
├── version
├── freertos-kernel/        FreeRTOS kernel (submodule)
├── standard-peripheral/    GigaDevice GD32E23x library and CMSIS, unmodified
├── peripherals/
│   ├── common/rc.h         return codes
│   └── adc/ clock/ exti/ flash/ gpio/ i2c/ lin/ pwm/ uart/  <name>.c  <name>.h  README.md
├── devices/                bq4050/ fxl6408/ is31fl/ lp5817/ pac1711/ pac1921/ tps25751d/
├── scripts/
│   ├── gd32e230x8.ld       linker script: 64 KB flash, 8 KB RAM, no bootloader
│   ├── gd32e23x.mk         compiler and linker flags
│   └── openocd_stlink.cfg  OpenOCD configuration for an ST-Link
├── template/               files every project needs; copy and adapt them
│   ├── product_template.h  the settings the drivers read; copy as product.h
│   ├── gd32e23x_libopt.h   the peripheral headers gd32e23x.h includes
│   └── FreeRTOSConfig.h    kernel settings
└── examples/
    └── blinky/             a FreeRTOS task toggles PA0 every 500 ms
```

- `peripherals/` holds the drivers for the GD32's own peripherals. `peripherals/uart/` holds `uart.c` and `uart_driver.h`.
- `devices/` holds the drivers for external parts, built only on the peripheral drivers. Each folder holds `<name>.c`, `<name>.h` and `README.md`.
- Each driver's README lists its `product.h` settings, API and use.

## Use with FreeRTOS

1. Add the library to your firmware with its kernel submodule:
   `git submodule add https://github.com/AhmedKishki/gd32e23x-custom-driver-freertos.git custom_driver`, then `git submodule update --init --recursive`.
2. Copy the files in `template/` onto the include path and adapt them: `product_template.h` as `product.h` with the settings of the drivers you use filled in, `gd32e23x_libopt.h` and `FreeRTOSConfig.h`.
3. List the sources to compile in a manifest (a make file such as `driver_modules.mk`) as `<folder>/<file>` without `.c`, including the drivers each one is built on (its README's "Built on"):
   `DRIVER_MODULES := peripherals/gpio/gpio peripherals/i2c/i2c devices/lp5817/lp5817`
4. In your Makefile:
   - compile the manifest's sources (`<folder>/<file>.c`), `standard-peripheral/cmsis/source/*.c`, `standard-peripheral/source/*.c`, `standard-peripheral/cmsis/gcc_startup/startup_gd32e23x.S`, and the kernel: `freertos-kernel/*.c`, its port `freertos-kernel/portable/GCC/ARM_CM23_NTZ/non_secure/*.c` and, with dynamic allocation as in the template, one heap from `freertos-kernel/portable/MemMang/`
   - put on the include path every folder in `peripherals/` and `devices/`, `standard-peripheral/cmsis/include`, `standard-peripheral/include`, `freertos-kernel/include`, the port folder, and the folders holding `product.h`, `gd32e23x_libopt.h` and `FreeRTOSConfig.h`
   - define `GD32E230` or `GD32E231`, and `CUSTOM_DRIVER_USE_FREERTOS`
   - link with a linker script such as `scripts/gd32e230x8.ld`
   - with `adc` or `flash`, set `configSUPPORT_STATIC_ALLOCATION` to 1 (they create static mutexes), and set `configKERNEL_PROVIDED_STATIC_MEMORY` to 1 or supply `vApplicationGetIdleTaskMemory()` and, with `configUSE_TIMERS`, `vApplicationGetTimerTaskMemory()`

   `scripts/gd32e23x.mk` sets these flags for a GD32E230, except the folders holding your own files: set `CUSTOM_DRIVER` to the library's path, then include it.
5. Before `vTaskStartScheduler()` you may call `clock_init()`, the init calls (`i2c_init()`, `adc_init()`, `flash_init()`, `lin_init()`) and `lin_register_task()`: they need no running scheduler. Calls that wait on a mutex, call `vTaskDelay` or time out on the tick count (I2C transfers, ADC reads, flash erase and write, `lin_poll()`, device-driver bus calls) need the running scheduler: make them from tasks.

## Example

`examples/blinky/` follows these steps, with its sources listed in its Makefile. `make` builds `build/blinky.elf`; `make flash` writes it through an ST-Link with `scripts/openocd_stlink.cfg`.

## Return codes

`peripherals/common/rc.h`: a return code of 0 or more is success and may carry a value, such as an ADC reading; `OK` is 0. Every error is negative: `BADPARAM`, `NOTREADY`, `TIMEOUT`, `BUSY`, `FAULT`, `ADC_ERR_*` and `I2C_ERR_*`. Test a result with `< 0`.

## Version

`DRIVER_FW` in `version` is the library version: its major number changes when `product.h` settings or manifest paths must change, its minor number otherwise.

## License

MIT, see `LICENSE`. `standard-peripheral/`, `freertos-kernel/` and `scripts/openocd_stlink.cfg` (GPL-2.0-or-later) keep their own licences.
