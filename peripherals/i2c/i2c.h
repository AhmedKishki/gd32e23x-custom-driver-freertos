#pragma once

#include <stddef.h>
#include <stdint.h>

#include "product.h"

/*
 * Addresses passed to this driver use the GD32 8-bit write-address format.
 * Examples: BQ4050 0x16, TPS25751 0x40, FXL6408 0x86, PAC1921 0x98.
 */

/* I2C pin / peripheral configuration lives in the global product.h. */

/* ==== Driver limits ==== */
#define I2C_TIMEOUT_MS              30U
#define I2C_TIMEOUT_SPINS           1000000U
#define I2C_BURST_CHUNK_MAX         4095U
#define I2C_BURST_DELAY_MS          5U
#define I2C_RECOVERY_CLOCKS         9U
#define I2C_RECOVERY_DELAY_ITER     800U
#define I2C_RECOVERY_STRETCH_ITER   100000U


int i2c_init(void);
int i2c_recover_bus(void);

int i2c_read_contiguous(uint32_t slave_address, uint8_t reg_address,
                        uint8_t *out, uint8_t length);
int i2c_write_contiguous(uint32_t slave_address, uint8_t reg_address,
                         const uint8_t *data, uint8_t length);
int i2c_write_burst(uint32_t target_address, const uint8_t *data,
                    size_t total_size);

int i2c_smbus_write_byte(uint32_t slave_address, uint8_t reg_address,
                         const uint8_t *data);
int i2c_smbus_read_byte(uint32_t slave_address, uint8_t reg_address,
                        uint8_t *out);
int i2c_smbus_write_word(uint32_t slave_address, uint8_t reg_address,
                         const uint8_t *data);
int i2c_smbus_read_word(uint32_t slave_address, uint8_t reg_address,
                        uint8_t *out);
int i2c_smbus_write_block(uint32_t slave_address, uint8_t reg_address,
                          const uint8_t *block, uint8_t write_size);
/* Reads exactly read_size payload bytes. A larger advertised SMBus byte
 * count is valid, which permits TPS25751 DATA1 prefix reads. */
int i2c_smbus_read_block(uint32_t slave_address, uint8_t reg_address,
                         uint8_t *block, uint8_t read_size);

size_t i2c_scan(uint8_t *out_addrs, size_t num_addrs);