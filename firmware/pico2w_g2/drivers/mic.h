#pragma once
#include <stdbool.h>
#include <stdint.h>

// INMP441 on PIO I2S RX (0.14.9; ported from g2_hardware_test): data GP4, the clocks of the I2S output
// (BCLK GP16, LRCLK GP17), L/R pin to GND = left slot. Used only by Check → Микрофон: the microphone is
// never on otherwise (privacy rule, MICROPHONE.md). The DMA interrupt keeps the RMS and peak of every
// block, so a long main-loop pass loses nothing.
void mic_init(void);
void mic_start(void);               // also starts the I2S clock with silence if nothing plays
void mic_stop(void);
bool mic_active(void);
void mic_service(void);             // call often: keeps the clock running and re-synchronises after a new sound
// Level since the last call (and reset): RMS and peak in dBFS of the 24-bit samples; -120 without data.
bool mic_take(float *rms_db, float *peak_db, uint32_t *samples);
uint32_t mic_lost(void);            // blocks the DMA could not hand over (should stay 0)
bool mic_right_slot(void);          // data also in the right slot: the L/R pin is not at GND
// Voice commands (0.15.0): the left slot decimated to 11025 Hz (mean of four) into a ring of 0.37 s, read
// by the main loop. The clock must run at 44.1 kHz (nothing else playing).
void mic_capture(bool on);
unsigned mic_read(int16_t *out, unsigned max);
uint32_t mic_capture_lost(void);    // samples overwritten before they were read
