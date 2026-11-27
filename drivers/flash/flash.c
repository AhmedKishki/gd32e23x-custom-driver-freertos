#include "flash.h"
#include "product.h"
#include "rc.h"

#ifdef CUSTOM_DRIVER_USE_FREERTOS
#include "FreeRTOS.h"
#include "semphr.h"

static StaticSemaphore_t flash_mutex_buf;
static SemaphoreHandle_t flash_mutex;
#endif

static int flash_fmc_result(fmc_state_enum state)
{
    switch (state) {
    case FMC_READY:
        return OK;
    case FMC_BUSY:
        return BUSY;
    case FMC_TOERR:
        return TIMEOUT;
    case FMC_PGERR:
    case FMC_PGAERR:
    case FMC_WPERR:
    default:
        return FAULT;
    }
}

static void flash_clear_operation_flags(void)
{
    fmc_flag_clear(FMC_FLAG_END | FMC_FLAG_WPERR |
                   FMC_FLAG_PGERR | FMC_FLAG_PGAERR);
}

static int flash_finish_operation(fmc_state_enum state)
{
    int result = flash_fmc_result(state);

    if ((result == OK) &&
        ((fmc_flag_get(FMC_FLAG_WPERR) != RESET) ||
         (fmc_flag_get(FMC_FLAG_PGERR) != RESET) ||
         (fmc_flag_get(FMC_FLAG_PGAERR) != RESET))) {
        result = FAULT;
    }

    flash_clear_operation_flags();
    return result;
}

static int flash_lock(void)
{
#ifdef CUSTOM_DRIVER_USE_FREERTOS
    if (flash_mutex == NULL) {
        return NOTREADY;
    }

    return (xSemaphoreTake(flash_mutex, portMAX_DELAY) == pdTRUE) ? OK : BUSY;
#else
    return OK;
#endif
}

static void flash_unlock(void)
{
#ifdef CUSTOM_DRIVER_USE_FREERTOS
    xSemaphoreGive(flash_mutex);
#endif
}

static int flash_erase_page_unlocked(uint32_t page_address)
{
    int result;

    flash_clear_operation_flags();
    result = flash_finish_operation(fmc_page_erase(page_address));
    return result;
}

static int flash_program_word_unlocked(uint32_t address, uint32_t word)
{
    int result;

    flash_clear_operation_flags();
    result = flash_finish_operation(fmc_word_program(address, word));

    if ((result == OK) && (flash_read_word(address) != word)) {
        result = FAULT;
    }

    return result;
}

static int flash_program_words_unlocked(uint32_t address,
                                        const uint32_t *data,
                                        size_t word_count)
{
    for (size_t i = 0U; i < word_count; i++) {
        const uint32_t word_address =
            address + ((uint32_t)i * sizeof(uint32_t));
        int result;

        if ((word_address % FLASH_PAGE_SIZE) == 0U) {
            result = flash_erase_page_unlocked(word_address);
            if (result != OK) {
                return result;
            }
        }

        result = flash_program_word_unlocked(word_address, data[i]);
        if (result != OK) {
            return result;
        }
    }

    return OK;
}

static int flash_program_bytes_unlocked(uint32_t address,
                                        const uint8_t *data, size_t len)
{
    for (size_t offset = 0U; offset < len; offset += sizeof(uint32_t)) {
        const uint32_t word =
            (uint32_t)data[offset] |
            ((uint32_t)data[offset + 1U] << 8U) |
            ((uint32_t)data[offset + 2U] << 16U) |
            ((uint32_t)data[offset + 3U] << 24U);
        int result = flash_program_word_unlocked((uint32_t)offset + address,
                                                 word);

        if (result != OK) {
            return result;
        }
    }

    return OK;
}

void flash_init(void)
{
#ifdef CUSTOM_DRIVER_USE_FREERTOS
    flash_mutex = xSemaphoreCreateMutexStatic(&flash_mutex_buf);
#endif
}

uint32_t flash_read_word(uint32_t address)
{
    return *(const volatile uint32_t *)address;
}

int flash_erase_page(uint32_t page_address)
{
    int result;
    int lock_result;

    if ((page_address % FLASH_PAGE_SIZE) != 0U) {
        return BADPARAM;
    }
    lock_result = flash_lock();
    if (lock_result != OK) {
        return lock_result;
    }

    fmc_unlock();
    result = flash_erase_page_unlocked(page_address);
    fmc_lock();
    __DSB();
    __ISB();

    flash_unlock();
    return result;
}

int flash_write_words(uint32_t address, const uint32_t *data,
                      size_t word_count)
{
    int result;
    int lock_result;

    if ((data == NULL) || (word_count == 0U) ||
        ((address % sizeof(uint32_t)) != 0U) ||
        (((uintptr_t)data % sizeof(uint32_t)) != 0U) ||
        (word_count > ((UINT32_MAX - address) / sizeof(uint32_t)))) {
        return BADPARAM;
    }
    lock_result = flash_lock();
    if (lock_result != OK) {
        return lock_result;
    }

    fmc_unlock();
    result = flash_program_words_unlocked(address, data, word_count);
    fmc_lock();
    __DSB();
    __ISB();

    flash_unlock();
    return result;
}

void flash_load(void *dst, uint32_t src_addr, size_t len)
{
    uint32_t       *d = (uint32_t *)dst;
    const uint32_t *s = (const uint32_t *)src_addr;
    size_t num_words = len / sizeof(uint32_t);

    for (size_t i = 0; i < num_words; i++) {
        /* An erased flash word reads 0xFFFFFFFF; report it as 0. */
        d[i] = (s[i] == 0xFFFFFFFFU) ? 0U : s[i];
    }
}

int flash_save(const void *src, uint32_t dst_addr, size_t len)
{
    int result;
    int lock_result;

    if ((src == NULL) || (len == 0U) ||
        ((len % sizeof(uint32_t)) != 0U) ||
        ((dst_addr % FLASH_PAGE_SIZE) != 0U) ||
        (len > FLASH_PAGE_SIZE)) {
        return BADPARAM;
    }
    lock_result = flash_lock();
    if (lock_result != OK) {
        return lock_result;
    }

    fmc_unlock();

    result = flash_erase_page_unlocked(dst_addr);
    if (result == OK) {
        result = flash_program_bytes_unlocked(dst_addr, src, len);
    }

    fmc_lock();
    __DSB();
    __ISB();

    flash_unlock();
    return result;
}
