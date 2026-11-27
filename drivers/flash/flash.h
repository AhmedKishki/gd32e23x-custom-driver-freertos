#pragma once

#include <stddef.h>
#include <stdint.h>

/*
 * Shared GD32 flash driver.
 *
 * This driver owns only the blocking FMC operations; the caller supplies the
 * addresses, the data and its policy. FLASH_PAGE_SIZE comes from product.h. It
 * builds bare-metal and, with CUSTOM_DRIVER_USE_FREERTOS, for FreeRTOS.
 */
void flash_init(void);
uint32_t flash_read_word(uint32_t address);

/* Erase one page. page_address must be FLASH_PAGE_SIZE aligned. */
int flash_erase_page(uint32_t page_address);

/* Program aligned words. A page is erased when the write reaches its first
 * word, so start on a page boundary. The caller owns address-range policy. */
int flash_write_words(uint32_t address, const uint32_t *data,
                      size_t word_count);

/* flash_save() erases the target page and keeps none of its other words: to
 * keep them, pass a complete page image. */
void flash_load(void *dst, uint32_t src_addr, size_t len);
int flash_save(const void *src, uint32_t dst_addr, size_t len);
