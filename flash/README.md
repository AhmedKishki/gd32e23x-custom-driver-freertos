# flash

Blocking page erase and word programming of the GD32E23x on-chip flash. Built on: none.

## product.h

- `FLASH_PAGE_SIZE`: flash page size in bytes; required.

## API

| Call | Does |
| --- | --- |
| `flash_init()` | Creates the driver mutex in a FreeRTOS build; does nothing in a bare-metal one. |
| `flash_read_word(address)` | Returns the word at `address`. |
| `flash_erase_page(page_address)` | Erases one page; `BADPARAM` unless `page_address` is a multiple of `FLASH_PAGE_SIZE`. |
| `flash_write_words(address, data, word_count)` | Programs `word_count` words and reads each back; `BADPARAM` for null or empty data, or an `address` or `data` that is not word-aligned. |
| `flash_load(dst, src_addr, len)` | Copies `len / 4` words from `src_addr` to `dst`, reading an erased word (`0xFFFFFFFF`) as 0. `dst` and `src_addr` must be word-aligned; it does not check. |
| `flash_save(src, dst_addr, len)` | Erases the page at `dst_addr`, then programs `len` bytes; `BADPARAM` unless `dst_addr` is page-aligned and `len` is a nonzero multiple of 4 up to `FLASH_PAGE_SIZE`. |

## Use

- Erase, write and save return `OK`, `BADPARAM`, `BUSY`, `TIMEOUT`, `NOTREADY` (FreeRTOS build, before `flash_init()`) or `FAULT` (a programming or write-protect error, or a word that reads back wrong).
- Define `CUSTOM_DRIVER_USE_FREERTOS` in a FreeRTOS build: a static mutex then serialises erase, write and save between tasks, and `flash_init()` must run first. Without it `flash.c` builds bare-metal, with no locking.
- `flash_write_words()` erases a page when the write reaches that page's first word, so start on a page boundary. The driver does not check the address range.
- `flash_save()` keeps none of the page's other words: to keep them, pass a complete page image.
