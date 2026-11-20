# gd32e23x-custom-driver-freertos

GD32E23x drivers for FreeRTOS firmware.

## Layout

```text
custom_driver/
├── README.md
├── LICENSE
├── product_template.h      the settings the drivers read; copy as product.h
├── version
├── freertos-kernel/        FreeRTOS kernel (submodule)
├── gd32e23x/               GigaDevice GD32E23x library and CMSIS, unmodified
├── common/rc.h             return codes
├── adc/ clock/ flash/ gpio/ i2c/ lin/ uart/        <name>.c  <name>.h  README.md
└── device/                 bq4050/ fxl6408/ is31fl/ lp5817/ pac1711/ pac1921/ tps25751d/
```

- The top-level driver folders are for the GD32's own peripherals. `uart/` holds `uart.c` and `uart_driver.h`.
- `device/` holds external parts, built only on the top-level drivers. Each folder holds `<name>.c`, `<name>.h` and `README.md`.
- Each driver's README lists its `product.h` settings, API and use.

## Use with FreeRTOS

1. Add the library to your firmware with its kernel submodule:
   `git submodule add https://github.com/AhmedKishki/gd32e23x-custom-driver-freertos.git custom_driver`, then `git submodule update --init --recursive`.
2. Copy `product_template.h` as `product.h` onto the include path and fill in the settings of the drivers you use.
3. Supply `gd32e23x_libopt.h`, which `gd32e23x.h` includes: one line, `#include "product.h"`.
4. List the sources to compile in a manifest (a make file such as `driver_modules.mk`) as `<folder>/<file>` without `.c`, including the drivers each one is built on (its README's "Built on"):
   `DRIVER_MODULES := gpio/gpio i2c/i2c device/lp5817/lp5817`
5. In your Makefile:
   - compile the manifest's sources (`<folder>/<file>.c`), `gd32e23x/cmsis/source/*.c`, `gd32e23x/source/*.c`, `gd32e23x/cmsis/gcc_startup/startup_gd32e23x.S`, and the kernel: `freertos-kernel/*.c` and its port `freertos-kernel/portable/GCC/ARM_CM23_NTZ/non_secure/*.c`
   - put on the include path `common/`, every driver folder (`*/` and `device/*/`), `gd32e23x/cmsis/include`, `gd32e23x/include`, `freertos-kernel/include`, the port folder, and the folders holding `product.h`, `gd32e23x_libopt.h` and `FreeRTOSConfig.h`
   - define `GD32E230` or `GD32E231`, and `CUSTOM_DRIVER_USE_FREERTOS`
   - with `adc` or `flash`, set `configSUPPORT_STATIC_ALLOCATION` to 1 (they create static mutexes), and set `configKERNEL_PROVIDED_STATIC_MEMORY` to 1 or supply `vApplicationGetIdleTaskMemory()` and, with `configUSE_TIMERS`, `vApplicationGetTimerTaskMemory()`
6. Before `vTaskStartScheduler()` you may call `clock_init()`, the init calls (`i2c_init()`, `adc_init()`, `flash_init()`, `lin_init()`) and `lin_register_task()`: they need no running scheduler. Calls that wait on a mutex, call `vTaskDelay` or time out on the tick count (I2C transfers, ADC reads, flash erase and write, `lin_poll()`, device-driver bus calls) need the running scheduler: make them from tasks.

## Return codes

`common/rc.h`: `OK` is 0 and every error is negative: `BADPARAM`, `NOTREADY`, `TIMEOUT`, `BUSY`, `FAULT`, `ADC_ERR_*` and `I2C_ERR_*`.

## Version

`DRIVER_FW` in `version` is the library version: its major number changes when `product.h` settings or manifest paths must change, its minor number otherwise.

## License

MIT, see `LICENSE`. `gd32e23x/` and `freertos-kernel/` keep their own licences.
