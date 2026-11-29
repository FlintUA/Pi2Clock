#include "bme280.h"
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/i2c.h"

// Compensation formulas from the Bosch BME280 datasheet (section 4.2.3, integer versions).
static uint8_t addr, chip;
static uint16_t T1, P1; static int16_t T2, T3, P2, P3, P4, P5, P6, P7, P8, P9;
static uint8_t H1, H3; static int16_t H2, H4, H5; static int8_t H6;
static int32_t t_fine;

static bool rd(uint8_t reg, uint8_t *b, unsigned n) {
    return i2c_write_timeout_us(i2c0, addr, &reg, 1, true, 20000) == 1 &&
           i2c_read_timeout_us(i2c0, addr, b, n, false, 20000) == (int)n;
}
static bool wr(uint8_t reg, uint8_t v) {
    uint8_t b[2] = {reg, v};
    return i2c_write_timeout_us(i2c0, addr, b, 2, false, 20000) == 2;
}

bool bme280_init(void) {
    static const uint8_t candidates[] = {0x76, 0x77};
    chip = 0;
    for (unsigned i = 0; i < 2 && !chip; ++i) {
        addr = candidates[i];
        uint8_t id;
        if (rd(0xD0, &id, 1) && (id == 0x60 || id == 0x58)) chip = id;
    }
    if (!chip) { puts("[BME] no BME280/BMP280 at 0x76/0x77"); return false; }
    wr(0xE0, 0xB6); sleep_ms(5);                       // soft reset
    uint8_t c[26];
    if (!rd(0x88, c, 26)) return chip = 0, false;
    T1 = (uint16_t)(c[1] << 8 | c[0]); T2 = (int16_t)(c[3] << 8 | c[2]); T3 = (int16_t)(c[5] << 8 | c[4]);
    P1 = (uint16_t)(c[7] << 8 | c[6]); P2 = (int16_t)(c[9] << 8 | c[8]); P3 = (int16_t)(c[11] << 8 | c[10]);
    P4 = (int16_t)(c[13] << 8 | c[12]); P5 = (int16_t)(c[15] << 8 | c[14]); P6 = (int16_t)(c[17] << 8 | c[16]);
    P7 = (int16_t)(c[19] << 8 | c[18]); P8 = (int16_t)(c[21] << 8 | c[20]); P9 = (int16_t)(c[23] << 8 | c[22]);
    H1 = c[25];
    if (chip == 0x60) {
        uint8_t h[7];
        if (!rd(0xE1, h, 7)) return chip = 0, false;
        H2 = (int16_t)(h[1] << 8 | h[0]); H3 = h[2];
        H4 = (int16_t)((int8_t)h[3] * 16 | (h[4] & 0x0F));
        H5 = (int16_t)((int8_t)h[5] * 16 | (h[4] >> 4));
        H6 = (int8_t)h[6];
    }
    printf("[BME] chip ID 0x%02X at 0x%02X: %s\n", chip, addr,
           chip == 0x60 ? "BME280 (temperature, pressure, humidity)" : "BMP280 - NO humidity sensor");
    return true;
}

bool bme280_present(void) { return chip != 0; }
bool bme280_has_humidity(void) { return chip == 0x60; }
uint8_t bme280_address(void) { return addr; }

bool bme280_read(float *celsius, float *hpa, float *humidity) {
    if (!chip) return false;
    if (chip == 0x60 && !wr(0xF2, 0x01)) return false; // humidity x1 (before ctrl_meas)
    if (!wr(0xF4, (1 << 5) | (1 << 2) | 0x01)) return false;  // T x1, P x1, forced mode
    uint8_t status = 0x08;
    for (int i = 0; i < 50 && (status & 0x08); ++i) { sleep_ms(1); rd(0xF3, &status, 1); }
    uint8_t d[8];
    if (!rd(0xF7, d, chip == 0x60 ? 8 : 6)) return false;
    int32_t adc_p = (int32_t)d[0] << 12 | (int32_t)d[1] << 4 | d[2] >> 4;
    int32_t adc_t = (int32_t)d[3] << 12 | (int32_t)d[4] << 4 | d[5] >> 4;
    int32_t v1 = ((((adc_t >> 3) - ((int32_t)T1 << 1))) * T2) >> 11;
    int32_t v2 = (((((adc_t >> 4) - (int32_t)T1) * ((adc_t >> 4) - (int32_t)T1)) >> 12) * T3) >> 14;
    t_fine = v1 + v2;
    *celsius = (float)((t_fine * 5 + 128) >> 8) / 100.0f;
    int64_t p1 = (int64_t)t_fine - 128000, p2 = p1 * p1 * P6;
    p2 += (p1 * P5) << 17; p2 += (int64_t)P4 << 35;
    p1 = ((p1 * p1 * P3) >> 8) + ((p1 * P2) << 12);
    p1 = (((int64_t)1 << 47) + p1) * P1 >> 33;
    if (p1 == 0) return false;
    int64_t p = 1048576 - adc_p;
    p = (((p << 31) - p2) * 3125) / p1;
    p1 = ((int64_t)P9 * (p >> 13) * (p >> 13)) >> 25;
    p2 = ((int64_t)P8 * p) >> 19;
    p = ((p + p1 + p2) >> 8) + ((int64_t)P7 << 4);
    *hpa = (float)p / 25600.0f;
    *humidity = -1.0f;
    if (chip == 0x60) {
        int32_t adc_h = (int32_t)d[6] << 8 | d[7];
        int32_t x = t_fine - 76800;
        x = (((((adc_h << 14) - ((int32_t)H4 << 20) - ((int32_t)H5 * x)) + 16384) >> 15) *
             (((((((x * (int32_t)H6) >> 10) * (((x * (int32_t)H3) >> 11) + 32768)) >> 10) + 2097152) *
               (int32_t)H2 + 8192) >> 14));
        x -= (((((x >> 15) * (x >> 15)) >> 7) * (int32_t)H1) >> 4);
        x = x < 0 ? 0 : x > 419430400 ? 419430400 : x;
        *humidity = (float)(x >> 12) / 1024.0f;
    }
    return true;
}
