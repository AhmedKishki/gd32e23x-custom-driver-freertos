#pragma once

/**
 * @brief Sets the PAC1711 up for Single-shot Awake Average measurements of
 *        PAC1711_SAMPLE_COUNT samples. Call from a task: it blocks for the
 *        power-up wait and two measurement waits.
 * @return OK, or the negative error code of the failed I2C transfer.
 */
int pac1711_init(void);

/**
 * @brief Measures the average power of one shot: sends REFRESH, waits
 *        PAC1711_MEASUREMENT_WAIT_MS, then reads ACC_COUNT and VACC. Call from a
 *        task, after pac1711_init.
 * @return The power in mW (rc >= 0), NOTREADY when ACC_COUNT is 0, or the
 *         negative error code of the failed I2C transfer.
 */
int pac1711_measure_power_mw(void);
