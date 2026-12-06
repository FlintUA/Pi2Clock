#pragma once
#include <stdbool.h>
#include <stdint.h>

// Test sources for the I2S output: a sine tone and MP3 files from the SPI card (Helix).
bool player_tone(unsigned hz, uint32_t sample_rate);   // continuous sine, left and right
bool player_mp3(const char *path);                     // 8.3 path, for example 08/001.mp3
// WAV PCM 16-bit from the card (chimes, signals, later speech); false quietly if the file is missing.
bool player_wav(const char *path);                     // 8.3 path, folders allowed
bool player_wav_playing(void);
// Gapless continuation: at the end of a WAV the player asks for the next file (same rate and channels)
// and keeps playing without stopping the I2S output. Cleared by player_stop() and by every new source.
typedef bool (*player_chain_fn)(char *path, unsigned size);
// Where the current sound plays and why (0.13.4): on the speaker; on the clock because its route says so;
// on the clock although the speaker was wanted: no speaker stream, the speaker took no audio, or the
// speaker runs at another rate than 44.1 kHz (speaker_rate).
typedef enum { PLAYER_OUT_ROUTE, PLAYER_OUT_SPEAKER, PLAYER_OUT_NO_SPEAKER, PLAYER_OUT_STALLED, PLAYER_OUT_RATE } player_out_why_t;
player_out_why_t player_out_why(uint32_t *speaker_rate);
bool player_wav_chain(const char *path, player_chain_fn next);   // next file of the same format at each end (0.13.2)
void player_set_chain(player_chain_fn next);
// Diagnosis: read speed, CRC of two reads, peak, clipping and sudden jumps of a WAV on the card.
bool player_wav_check(const char *path);
// Built-in bell strikes (hourly chime without files on the card), interval_ms apart.
bool player_bell(unsigned strikes, unsigned interval_ms);
// Timer/alarm signal: groups of `beeps` short 880 Hz tones, then a pause, repeated until stopped.
bool player_alert(unsigned beeps);
bool player_alerting(void);
// Note sequence at 44.1 kHz (hz 0 = rest); the table must stay valid while it plays.
typedef struct { uint16_t hz, ms; } player_note_t;
bool player_pattern(const player_note_t *notes, unsigned count, bool loop, const char *label);
bool player_pattern_playing(void);
void player_stop(void);
bool player_pause(void);                               // MP3 and WAV; position kept
bool player_resume(void);
bool player_paused(void);
uint32_t player_position_s(void);                      // seconds decoded in the current MP3
// Resuming music (0.9.7): the place in the current MP3 or WAV, about half a second back (what is still
// queued for the amplifier or the speaker is not lost); the next player_mp3()/player_wav() of the same
// file starts there (one start only, like the route).
typedef struct { bool valid; uint32_t offset; uint64_t frames; } player_mark_t;
bool player_mark(player_mark_t *m);
void player_start_at(const player_mark_t *m);
// 0.9.8: the place where sound "id" stopped because the speaker went away (once; false otherwise).
bool player_lost_mark(uint32_t id, player_mark_t *m);
void player_service(void);                             // call often from the main loop
bool player_active(void);
// Bluetooth speaker output (0.9.0): when routed and a speaker streams at 44.1 kHz, the next sound started
// goes to the speaker (resampled to 44.1 kHz) instead of the amplifier. Without G2_ENABLE_BT: never.
// The caller sets the route before every start (0.9.1: per event); force sends every sound (USB test).
void player_route_bt(bool on);
void player_force_bt(bool on);
bool player_forced_bt(void);
bool player_bt_ready(void);          // a speaker streams and accepts audio
bool player_on_bt(void);             // the current sound goes to the speaker
uint32_t player_id(void);                              // 0 when idle; new with every start
const char *player_source(void);                       // "tone 440 Hz", "08/001.mp3", ""
void player_report(void);
// Longest main-loop gap between two player_service() calls since the last report (µs).
uint32_t player_max_gap_us(void);
typedef struct { uint32_t max_gap_us, underruns, min_ring_frames; unsigned min_queue_blocks; } player_perf_t;
void player_perf(player_perf_t *p, bool reset);   // `perf` (0.13.4): min values are UINT32_MAX / 99 when not measured
