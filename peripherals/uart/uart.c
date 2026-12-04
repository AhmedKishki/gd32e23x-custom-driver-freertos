#include "uart_driver.h"

#include <string.h>

#include "product.h"
#include "gd32e23x_usart.h"
#include "gpio.h"

#if !defined(UART_PERIPH) || !defined(UART_RCU) \
    || !defined(UART_GPIO_PORT) || !defined(UART_TX_PIN) \
    || !defined(UART_RX_PIN) || !defined(UART_TX_AF) \
    || !defined(UART_RX_AF)
#error "uart requires UART_PERIPH, UART_RCU, UART_GPIO_PORT, UART_TX_PIN, UART_RX_PIN, UART_TX_AF and UART_RX_AF in product.h"
#endif

_Static_assert(UART_TX_PIN != UART_RX_PIN,
               "UART_TX_PIN and UART_RX_PIN must be different pins");

#define UART_DRIVER_IRQn \
    ((UART_PERIPH == USART0) ? USART0_IRQn : USART1_IRQn)

_Static_assert((UART_PERIPH == USART0) || (UART_PERIPH == USART1),
    "UART_PERIPH must select USART0 or USART1");

#define UART_BAUDRATE                   57600U
#define UART_DETECT_GPIO_MODE           GPIO_MODE_INPUT
#define UART_DETECT_GPIO_PUPD           GPIO_PUPD_PULLDOWN
#define UART_DETECT_SETTLE_ITERATIONS   1000U
#define UART_GPIO_MODE                  GPIO_MODE_AF
#define UART_GPIO_PUPD                  GPIO_PUPD_PULLUP
#define UART_GPIO_OTYPE                 GPIO_OTYPE_PP
#define UART_GPIO_SPEED                 GPIO_OSPEED_50MHZ
#define UART_WORD_LENGTH                USART_WL_8BIT
#define UART_STOP_BITS                  USART_STB_1BIT
#define UART_PARITY                     USART_PM_NONE
#define UART_TRANSMIT_CONFIG            USART_TRANSMIT_ENABLE
#define UART_RECEIVE_CONFIG             USART_RECEIVE_ENABLE
#define UART_TIMEOUT_OUTER_ITERATIONS   1000U
#define UART_TIMEOUT_INNER_ITERATIONS   1000U

static const gpio_t uart_detect_pins = {
    .port  = UART_GPIO_PORT,
    .pin   = UART_TX_PIN | UART_RX_PIN,
    .mode  = UART_DETECT_GPIO_MODE,
    .pupd  = UART_DETECT_GPIO_PUPD,
    .otype = UART_GPIO_OTYPE,
    .speed = UART_GPIO_SPEED,
    .af    = -1,
};

static const gpio_t uart_tx = {
    .port  = UART_GPIO_PORT,
    .pin   = UART_TX_PIN,
    .mode  = UART_GPIO_MODE,
    .pupd  = UART_GPIO_PUPD,
    .otype = UART_GPIO_OTYPE,
    .speed = UART_GPIO_SPEED,
    .af    = UART_TX_AF,
};

static const gpio_t uart_rx = {
    .port  = UART_GPIO_PORT,
    .pin   = UART_RX_PIN,
    .mode  = UART_GPIO_MODE,
    .pupd  = UART_GPIO_PUPD,
    .otype = UART_GPIO_OTYPE,
    .speed = UART_GPIO_SPEED,
    .af    = UART_RX_AF,
};

static const gpio_t uart_pins = {
    .port  = UART_GPIO_PORT,
    .pin   = UART_TX_PIN | UART_RX_PIN,
    .mode  = UART_GPIO_MODE,
    .pupd  = UART_GPIO_PUPD,
    .otype = UART_GPIO_OTYPE,
    .speed = UART_GPIO_SPEED,
    .af    = -1,
};

bool uart_is_detected(void)
{
    (void)gpio_config(&uart_detect_pins);

    for (volatile uint32_t i = 0U;
         i < UART_DETECT_SETTLE_ITERATIONS; i++) {
        __NOP();
    }

    return gpio_read(&uart_tx) && gpio_read(&uart_rx);
}

void uart_init(void)
{
    (void)gpio_enable_clock(&uart_tx);
    rcu_periph_clock_enable(UART_RCU);

    gpio_configure_af(&uart_tx);
    gpio_configure_af(&uart_rx);
    gpio_configure_mode(&uart_pins);
    gpio_configure_output(&uart_tx);

    usart_deinit(UART_PERIPH);
    usart_baudrate_set(UART_PERIPH, UART_BAUDRATE);
    usart_word_length_set(UART_PERIPH, UART_WORD_LENGTH);
    usart_stop_bit_set(UART_PERIPH, UART_STOP_BITS);
    usart_parity_config(UART_PERIPH, UART_PARITY);
    usart_transmit_config(UART_PERIPH, UART_TRANSMIT_CONFIG);
    usart_receive_config(UART_PERIPH, UART_RECEIVE_CONFIG);
    usart_enable(UART_PERIPH);
}

void uart_deinit(void)
{
    uart_rx_interrupt_disable();
    uart_peripheral_deinit();
}

void uart_peripheral_deinit(void)
{
    usart_disable(UART_PERIPH);
    usart_deinit(UART_PERIPH);
}

void uart_write(const uint8_t *data, size_t length)
{
    if ((data == NULL) || (length == 0U)) {
        return;
    }

    for (size_t i = 0U; i < length; i++) {
        while (usart_flag_get(UART_PERIPH, USART_FLAG_TBE) == RESET) {
        }
        usart_data_transmit(UART_PERIPH, data[i]);
    }

    while (usart_flag_get(UART_PERIPH, USART_FLAG_TC) == RESET) {
    }
}

void uart_print_unsigned_int(uint32_t value)
{
    uint8_t buffer[10];
    size_t length = 0U;

    if (value == 0U) {
        static const uint8_t zero = '0';

        uart_write(&zero, 1U);
        return;
    }

    while (value > 0U) {
        buffer[length++] = (uint8_t)('0' + (value % 10U));
        value /= 10U;
    }

    for (size_t first = 0U, last = length - 1U; first < last;
         first++, last--) {
        const uint8_t digit = buffer[first];
        buffer[first] = buffer[last];
        buffer[last] = digit;
    }

    uart_write(buffer, length);
}

void uart_print_string(const char *string)
{
    if (string != NULL) {
        uart_write((const uint8_t *)string, strlen(string));
    }
}

void uart_print_int(int32_t value)
{
    if (value < 0) {
        static const uint8_t minus = '-';

        uart_write(&minus, 1U);
        uart_print_unsigned_int((uint32_t)(-(value + 1)) + 1U);
        return;
    }

    uart_print_unsigned_int((uint32_t)value);
}

void uart_write_rx_irq_masked(const uint8_t *data, size_t length)
{
    usart_interrupt_disable(UART_PERIPH, USART_INT_RBNE);
    uart_write(data, length);
    usart_interrupt_enable(UART_PERIPH, USART_INT_RBNE);
}

bool uart_read(uint8_t *data)
{
    if ((data == NULL) ||
        (usart_flag_get(UART_PERIPH, USART_FLAG_RBNE) == RESET)) {
        return false;
    }

    *data = (uint8_t)usart_data_receive(UART_PERIPH);
    return true;
}

bool uart_read_from_rx_interrupt(uint8_t *data)
{
    if ((data == NULL) ||
        (usart_interrupt_flag_get(UART_PERIPH,
                                  USART_INT_FLAG_RBNE) == RESET)) {
        return false;
    }

    *data = (uint8_t)usart_data_receive(UART_PERIPH);
    return true;
}

bool uart_read_timeout(uint8_t *data)
{
    if (data == NULL) {
        return false;
    }

    for (volatile uint32_t i = 0U;
         i < UART_TIMEOUT_OUTER_ITERATIONS; i++) {
        if (uart_read(data)) {
            return true;
        }

        for (volatile uint32_t j = 0U;
             j < UART_TIMEOUT_INNER_ITERATIONS; j++) {
        }
    }

    return false;
}

void uart_rx_interrupt_enable(uint8_t priority)
{
    usart_interrupt_enable(UART_PERIPH, USART_INT_RBNE);
    nvic_irq_enable(UART_DRIVER_IRQn, priority);
}

void uart_rx_interrupt_disable(void)
{
    usart_interrupt_disable(UART_PERIPH, USART_INT_RBNE);
    nvic_irq_disable(UART_DRIVER_IRQn);
}

void uart_clear_errors(void)
{
    usart_interrupt_flag_clear(UART_PERIPH, USART_INT_FLAG_ERR_FERR);
    usart_interrupt_flag_clear(UART_PERIPH, USART_INT_FLAG_ERR_ORERR);
}
