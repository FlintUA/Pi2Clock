#pragma once
#include <stdbool.h>
#include <stdint.h>

// DS3231 on I2C0 (G2: SDA GP0, SCL GP1), address 0x68. 24-hour mode.
typedef struct {
    uint16_t year; uint8_t month, day, weekday, hour, minute, second;
} ds3231_time_t;

bool ds3231_read(ds3231_time_t *t);
bool ds3231_write(const ds3231_time_t *t);            // also clears the oscillator-stop flag
bool ds3231_status(uint8_t *control, uint8_t *status); // registers 0x0E, 0x0F
bool ds3231_temperature(int *centi_celsius);           // 0.25 °C resolution
