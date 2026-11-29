#pragma once
#include <stdbool.h>
#include <stdint.h>

// Test sources for the I2S output: a sine tone and MP3 files from the SPI card (Helix).
bool player_tone(unsigned hz, uint32_t sample_rate);   // continuous sine, left and right
bool player_mp3(const char *path);                     // 8.3 path, for example 08/001.mp3
// Timer/alarm signal: groups of `beeps` short 880 Hz tones, then a pause, repeated until stopped.
bool player_alert(unsigned beeps);
bool player_alerting(void);
void player_stop(void);
void player_service(void);                             // call often from the main loop
bool player_active(void);
const char *player_source(void);                       // "tone 440 Hz", "08/001.mp3", ""
void player_report(void);
// Longest main-loop gap between two player_service() calls since the last report (µs).
uint32_t player_max_gap_us(void);
