#pragma once
#include <stdbool.h>
#include <stdint.h>

// BME280 on I2C0 (0x76 or 0x77). Detects a BMP280 (no humidity) by chip ID.
bool bme280_init(void);                 // false: not found
bool bme280_present(void);
bool bme280_has_humidity(void);
uint8_t bme280_address(void);
bool bme280_read(float *celsius, float *hpa, float *humidity);   // forced measurement
