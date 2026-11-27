# gd32e23x

The GigaDevice GD32E23x peripheral library with the CMSIS core it ships (`cmsis/`, `include/`, `source/`), unmodified. Update it from GigaDevice's GD32E23x firmware library, never here.

- `gd32e23x_libopt.h`, which `gd32e23x.h` includes, comes from `template/` (root README, step 2).
- Notices: BSD-3-Clause in the GigaDevice files and in `system_gd32e23x.*` (Arm copyright); Apache-2.0 in the Arm CMSIS core headers `core_cm23.h`, `cmsis_gcc.h`, `cmsis_compiler.h` and `cmsis_version.h`. `cmsis/source/syscalls.c` and `cmsis/gcc_startup/startup_gd32e23x.S` carry none.
