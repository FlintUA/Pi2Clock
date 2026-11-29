#pragma once
#include <stdbool.h>
#include <stdint.h>

// PIO I2S output to the MAX98357A with a DMA-fed queue of PCM blocks.
// The main loop fills blocks; the DMA interrupt plays them and plays silence on underrun.
#define AUDIO_BLOCK_FRAMES 1024u
#define AUDIO_BLOCKS 6u          // 6 x 1024 frames = about 139 ms at 44.1 kHz

void audio_out_init(void);
void audio_out_stop(void);                      // stop and empty the queue
void audio_out_start(uint32_t sample_rate);     // start playing what is queued (prefill first)
bool audio_out_running(void);
uint32_t audio_out_rate(void);
// Next free block (stereo frames packed as left<<16 | right), or NULL if the queue is full.
uint32_t *audio_out_acquire(void);
void audio_out_commit(void);
unsigned audio_out_queued(void);
uint32_t audio_out_underruns(void);   // blocks replaced by silence since start
uint32_t audio_out_played(void);      // blocks played since start
void audio_out_volume(unsigned percent);
unsigned audio_out_get_volume(void);
static inline uint32_t audio_pack(int16_t left, int16_t right, int32_t gain_q15) {
    int32_t l = ((int32_t)left * gain_q15) >> 15, r = ((int32_t)right * gain_q15) >> 15;
    return ((uint32_t)(uint16_t)l << 16) | (uint16_t)r;
}
int32_t audio_out_gain_q15(void);
