#pragma once
#include <stdbool.h>
#include <stdint.h>

// INMP441 on PIO I2S RX (data GP4, shared BCLK GP16 / LRCLK GP17, L/R pin to GND = left slot).
void mic_init(void);
void mic_start(unsigned seconds);   // level meter; starts the I2S clock with silence if idle
void mic_stop(void);
bool mic_active(void);
void mic_service(void);             // call often; prints levels every 0.5 s
float mic_level_dbfs(void);         // last RMS, dBFS
float mic_peak_dbfs(void);
