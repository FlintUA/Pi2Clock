#pragma once
#include <stdbool.h>
#include <stdint.h>

// Test sources for the I2S output: a sine tone and MP3 files from the SPI card (Helix).
bool player_tone(unsigned hz, uint32_t sample_rate);   // continuous sine, left and right
bool player_mp3(const char *path);                     // 8.3 path, for example 08/001.mp3
// Timer/alarm signal: groups of `beeps` short 880 Hz tones, then a pause, repeated until stopped.
bool player_alert(unsigned beeps);
bool player_alerting(void);
// Note sequence at 44.1 kHz (hz 0 = rest); the table must stay valid while it plays.
typedef struct { uint16_t hz, ms; } player_note_t;
bool player_pattern(const player_note_t *notes, unsigned count, bool loop, const char *label);
bool player_pattern_playing(void);
void player_stop(void);
bool player_pause(void);                               // MP3 only; position kept
bool player_resume(void);
bool player_paused(void);
uint32_t player_position_s(void);                      // seconds decoded in the current MP3
void player_service(void);                             // call often from the main loop
bool player_active(void);
const char *player_source(void);                       // "tone 440 Hz", "08/001.mp3", ""
void player_report(void);
// Longest main-loop gap between two player_service() calls since the last report (µs).
uint32_t player_max_gap_us(void);
