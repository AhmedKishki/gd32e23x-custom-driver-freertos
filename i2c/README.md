# i2c

I2C0 master of the GD32E23x: register, SMBus, raw burst and scan transactions, with bus recovery. Built on: gpio.

## product.h

- `I2C_GPIO_PORT`: port of both bus pins; required.
- `I2C_SCL_PIN`: SCL pin, differs from `I2C_SDA_PIN`; required.
- `I2C_SDA_PIN`: SDA pin; required.
- `I2C_SCL_AF`: SCL alternate function; required.
- `I2C_SDA_AF`: SDA alternate function; required.
- `I2C_SPEED_HZ`: bus rate in Hz, 10000 to 400000, that every device on the bus accepts; optional, default 100000.

## API

| Call | Does |
| --- | --- |
| `i2c_init()` | Configures the pins, I2C0 and its RX DMA channel, creates the bus mutex and checks that the bus is idle. |
| `i2c_recover_bus()` | Clocks SCL up to 9 times, sends STOP and reinitialises I2C0. |
| `i2c_read_contiguous(addr, reg, out, length)` | Writes `reg`, then reads `length` bytes (1 to 255). |
| `i2c_write_contiguous(addr, reg, data, length)` | Writes `reg` followed by `length` bytes (1 to 255). |
| `i2c_write_burst(addr, data, size)` | Writes `size` raw bytes with no register byte, in transfers of at most 4095 bytes with a 5 ms pause between them. |
| `i2c_smbus_write_byte(addr, reg, data)` | SMBus write of the byte at `data`. |
| `i2c_smbus_read_byte(addr, reg, out)` | SMBus read of one byte. |
| `i2c_smbus_write_word(addr, reg, data)` | SMBus write of the two bytes at `data`. |
| `i2c_smbus_read_word(addr, reg, out)` | SMBus read of two bytes. |
| `i2c_smbus_write_block(addr, reg, block, write_size)` | Writes `reg`, the count `write_size`, then those bytes. |
| `i2c_smbus_read_block(addr, reg, block, read_size)` | Reads the device's count and `read_size` bytes; `I2C_ERR_PROTOCOL` if the device announces fewer, a larger count is accepted. |
| `i2c_scan(out_addrs, num_addrs)` | Probes the 7-bit range 0x08 to 0x77, stores the 8-bit write address of each device that answers (unused entries 0xFF) and returns how many. It stops at the first bus error. |

## Use

- The driver owns I2C0 and DMA channel 2 (RX) and sets both pins open-drain with the internal pull-up.
- Addresses are 8-bit write addresses: the 7-bit address shifted left, so even and at most 0xFE (0x16 for 7-bit 0x0B). Anything else returns `BADPARAM`.
- Call `i2c_init()` first: until then the other calls return `NOTREADY` and `i2c_scan()` returns 0. `i2c_init()` is safe before the scheduler starts and returns `BUSY` if a transaction is running.
- Each call holds the bus mutex for its transaction, so any task may call. It blocks on the mutex, then busy-polls each bus event for up to 30 ms without yielding.
- On a timeout, bus error, lost arbitration or overrun the driver recovers the bus once, then returns the error (`I2C_ERR_*` or `TIMEOUT`).
