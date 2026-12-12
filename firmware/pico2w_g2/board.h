#pragma once
// Pi2Clock G2 pin map (doc/generations/g2/HARDWARE.md), prototype of 2026-11-29.
#define G2_PIN_I2C_SDA      0    // I2C0: DS3231 0x68, BME280 0x76/0x77, MCP23017 0x20
#define G2_PIN_I2C_SCL      1
#define G2_PIN_WS2812       2    // via 74AHCT125
#define G2_PIN_OLED_DC      3
#define G2_PIN_MIC_SD       4    // INMP441: Check → Микрофон (0.14.9)
#define G2_PIN_ALERT        5    // external alert output (not used yet)
#define G2_PIN_KEY_LIGHT    6    // touch-key backlight (not used yet)
#define G2_PIN_OLED_CS      7
#define G2_PIN_SPI_MISO     8    // SPI1, shared by SD and OLED
#define G2_PIN_SD_CS        9
#define G2_PIN_SPI_SCK      10
#define G2_PIN_SPI_MOSI     11
#define G2_PIN_ENC_TIMER_DT 12
#define G2_PIN_ENC_TIMER_CLK 13
#define G2_PIN_ENC_VOL_DT   14
#define G2_PIN_ENC_VOL_CLK  15
#define G2_PIN_I2S_BCLK     16   // LRCLK = 17, DIN = 18
#define G2_PIN_I2S_DIN      18
#define G2_PIN_ENC_TIMER_SW 19
#define G2_PIN_ENC_VOL_SW   20
// Touch keys: MCP23017 GPA0..GPA4 with INTA on GP21 (Full), or directly on these pins (Base).
#define G2_PIN_MCP_INTA     21
#define G2_PIN_KEY_ALARM    21
#define G2_PIN_KEY_MODE     22
#define G2_PIN_KEY_MINUS    26
#define G2_PIN_KEY_SETTINGS 27
#define G2_PIN_KEY_TIMER_MODE 28
// OLED RES#: the plan uses an RC reset (-1). The prototype had RES# on GP6; pulsing it is
// harmless while nothing else is connected there.
#define G2_PIN_OLED_RESET   6
#define G2_SPI_HZ           2000000u   // SD margin on the prototype (sd-stress)
