#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* UART and LIN may share a USART, but their ownership is mutually exclusive;
 * uart_init() takes ownership by resetting and configuring that USART for
 * UART. */
bool uart_is_detected(void);
void uart_init(void);

/* Complete release for ordinary callers: masks the RX IRQ, then disables and
 * resets the peripheral. */
void uart_deinit(void);

/* Release only the USART peripheral. Use after uart_rx_interrupt_disable()
 * when the caller must preserve a specific interrupt-handoff sequence. */
void uart_peripheral_deinit(void);

/* Synchronous writes: the caller may reuse its buffer when this returns. */
void uart_write(const uint8_t *data, size_t length);
void uart_print_string(const char *string);
void uart_print_unsigned_int(uint32_t value);
void uart_print_int(int32_t value);

/* Mask the UART receive interrupt during a synchronous write. */
void uart_write_rx_irq_masked(const uint8_t *data, size_t length);

bool uart_read(uint8_t *data);
bool uart_read_from_rx_interrupt(uint8_t *data);
bool uart_read_timeout(uint8_t *data);
void uart_rx_interrupt_enable(uint8_t priority);
void uart_rx_interrupt_disable(void);
void uart_clear_errors(void);
