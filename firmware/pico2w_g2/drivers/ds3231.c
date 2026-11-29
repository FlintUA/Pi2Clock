#include "ds3231.h"
#include "hardware/i2c.h"

#define RTC_I2C i2c0
#define RTC_ADDR 0x68

static uint8_t bcd2bin(uint8_t v) { return (uint8_t)((v >> 4) * 10u + (v & 15u)); }
static uint8_t bin2bcd(uint8_t v) { return (uint8_t)(((v / 10u) << 4) | (v % 10u)); }

static bool read_regs(uint8_t reg, uint8_t *buf, unsigned n) {
    if (i2c_write_timeout_us(RTC_I2C, RTC_ADDR, &reg, 1, true, 20000) != 1) return false;
    return i2c_read_timeout_us(RTC_I2C, RTC_ADDR, buf, n, false, 20000) == (int)n;
}
static bool write_regs(uint8_t reg, const uint8_t *buf, unsigned n) {
    uint8_t out[16];
    if (n > sizeof out - 1) return false;
    out[0] = reg;
    for (unsigned i = 0; i < n; ++i) out[i + 1] = buf[i];
    return i2c_write_timeout_us(RTC_I2C, RTC_ADDR, out, n + 1, false, 20000) == (int)(n + 1);
}

bool ds3231_read(ds3231_time_t *t) {
    uint8_t r[7];
    if (!read_regs(0x00, r, 7)) return false;
    t->second = bcd2bin(r[0] & 0x7F);
    t->minute = bcd2bin(r[1] & 0x7F);
    if (r[2] & 0x40) { // 12-hour mode set by another device
        uint8_t h = bcd2bin(r[2] & 0x1F);
        t->hour = (uint8_t)((h % 12u) + ((r[2] & 0x20) ? 12u : 0u));
    } else t->hour = bcd2bin(r[2] & 0x3F);
    t->weekday = r[3] & 7u;
    t->day = bcd2bin(r[4] & 0x3F);
    t->month = bcd2bin(r[5] & 0x1F);
    t->year = (uint16_t)(2000u + bcd2bin(r[6]) + ((r[5] & 0x80) ? 100u : 0u));
    return true;
}

bool ds3231_write(const ds3231_time_t *t) {
    if (t->year < 2000 || t->year > 2099) return false;
    uint8_t r[7] = {bin2bcd(t->second), bin2bcd(t->minute), bin2bcd(t->hour), (uint8_t)(t->weekday ? t->weekday : 1),
                    bin2bcd(t->day), bin2bcd(t->month), bin2bcd((uint8_t)(t->year - 2000u))};
    if (!write_regs(0x00, r, 7)) return false;
    uint8_t status;
    if (!read_regs(0x0F, &status, 1)) return false;
    status &= (uint8_t)~0x80u; // clear OSF: the time is valid from now on
    return write_regs(0x0F, &status, 1);
}

bool ds3231_status(uint8_t *control, uint8_t *status) {
    uint8_t r[2];
    if (!read_regs(0x0E, r, 2)) return false;
    *control = r[0]; *status = r[1];
    return true;
}

bool ds3231_temperature(int *centi_celsius) {
    uint8_t r[2];
    if (!read_regs(0x11, r, 2)) return false;
    int16_t raw = (int16_t)(((uint16_t)r[0] << 8) | r[1]);
    *centi_celsius = (raw >> 6) * 25; // 10-bit two's complement in 0.25 degC steps
    return true;
}
