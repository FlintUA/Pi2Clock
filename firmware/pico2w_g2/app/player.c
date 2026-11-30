#include "player.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "audio_out.h"
#include "sd_fat32.h"
#include "helix_mp3.h"

static enum { SRC_NONE, SRC_TONE, SRC_MP3, SRC_ALERT, SRC_PATTERN } source;
static const player_note_t *notes;
static unsigned note_count, note_index;
static uint32_t note_pos, note_len;          // samples into / length of the current note
static bool notes_loop;
static uint32_t alert_pos, alert_period, alert_beeps;   // in samples
static char name[32];
static int16_t sine[256];
static uint32_t phase, phase_step;          // 24.8 fixed point index into sine[]
static helix_mp3_t decoder;
static helix_mp3_io_t io;
static bool decoder_open, paused;
static int16_t pcm[AUDIO_BLOCK_FRAMES * 2];
static uint64_t decode_us, decode_frames, last_service_us;
static uint32_t max_gap_us, short_reads;

static int io_seek(void *ctx, int offset) { (void)ctx; return offset >= 0 && sd_fat32_seek((uint32_t)offset) ? 0 : -1; }
static size_t io_read(void *ctx, void *data, size_t bytes) { (void)ctx; return sd_fat32_read(data, bytes); }

static bool fill_tone(uint32_t *block) {
    int32_t g = audio_out_gain_q15();
    const uint32_t beep = 44100u * 15u / 100u, slot = 2u * beep;   // 150 ms tone, 150 ms gap
    for (unsigned i = 0; i < AUDIO_BLOCK_FRAMES; ++i) {
        int16_t s = sine[(phase >> 8) & 255u];
        if (source == SRC_ALERT) {
            uint32_t p = alert_pos++ % alert_period;
            uint32_t in_slot = p % slot;
            bool on = p < alert_beeps * slot && in_slot < beep;
            // 5 ms fade in and out against clicks
            uint32_t edge = in_slot < 220u ? in_slot : beep - in_slot < 220u ? beep - in_slot : 220u;
            s = on ? (int16_t)((int32_t)s * (int32_t)edge / 220) : 0;
        }
        audio_set(block, i, s, s, g);
        phase += phase_step;
    }
    return true;
}

static void note_begin(void) {
    note_pos = 0;
    note_len = (uint32_t)notes[note_index].ms * 441u / 10u;
    phase_step = (uint32_t)((uint64_t)notes[note_index].hz * 256u * 256u / 44100u);
}

// Note sequence (alarm signal, birthday melody): 5 ms attack, 30 ms release, silence for hz 0.
static bool fill_pattern(uint32_t *block) {
    if (note_index >= note_count) return false;
    int32_t g = audio_out_gain_q15();
    for (unsigned i = 0; i < AUDIO_BLOCK_FRAMES; ++i) {
        int16_t s = 0;
        if (note_index < note_count) {
            if (notes[note_index].hz) {
                uint32_t attack = 220u, release = 1323u, left = note_len - note_pos;
                int32_t env = note_pos < attack ? (int32_t)(note_pos * 1000u / attack) :
                              left < release ? (int32_t)(left * 1000u / release) : 1000;
                s = (int16_t)((int32_t)sine[(phase >> 8) & 255u] * env / 1000);
                phase += phase_step;
            }
            if (++note_pos >= note_len) {
                if (++note_index >= note_count && notes_loop) note_index = 0;
                if (note_index < note_count) note_begin();
            }
        }
        audio_set(block, i, s, s, g);
    }
    return true;
}

static bool fill_mp3(uint32_t *block) {
    uint64_t t0 = time_us_64();
    size_t n = helix_mp3_read_pcm_frames_s16(&decoder, pcm, AUDIO_BLOCK_FRAMES);
    decode_us += time_us_64() - t0;
    decode_frames += n;
    if (!n) return false;
    if (n < AUDIO_BLOCK_FRAMES) ++short_reads;
    int32_t g = audio_out_gain_q15();
    for (size_t i = 0; i < AUDIO_BLOCK_FRAMES; ++i)
        audio_set(block, (unsigned)i, i < n ? pcm[2 * i] : 0, i < n ? pcm[2 * i + 1] : 0, g);
    return true;
}

static void prefill(void) {
    uint32_t *b;
    while ((b = audio_out_acquire()) != NULL) {
        bool ok = source == SRC_MP3 ? fill_mp3(b) : source == SRC_PATTERN ? fill_pattern(b) : fill_tone(b);
        if (!ok) break;
        audio_out_commit();
    }
}

bool player_tone(unsigned hz, uint32_t sample_rate) {
    player_stop();
    if (hz < 20 || hz > 20000) return false;
    for (unsigned i = 0; i < 256; ++i) sine[i] = (int16_t)(sinf(6.2831853f * (float)i / 256.0f) * 24000.0f);
    phase = 0;
    phase_step = (uint32_t)((uint64_t)hz * 256u * 256u / sample_rate);
    source = SRC_TONE;
    snprintf(name, sizeof name, "tone %u Hz", hz);
    prefill();
    audio_out_start(sample_rate);
    printf("[I2S] %s at %lu Hz, volume %u %%\n", name, (unsigned long)sample_rate, audio_out_get_volume());
    return true;
}

bool player_alert(unsigned beeps) {
    player_stop();
    if (beeps < 1) beeps = 1;
    if (beeps > 4) beeps = 4;
    for (unsigned i = 0; i < 256; ++i) sine[i] = (int16_t)(sinf(6.2831853f * (float)i / 256.0f) * 24000.0f);
    phase = 0;
    phase_step = (uint32_t)((uint64_t)880u * 256u * 256u / 44100u);
    alert_beeps = beeps; alert_pos = 0;
    alert_period = beeps * 2u * (44100u * 15u / 100u) + 44100u;   // groups, then 1 s pause
    source = SRC_ALERT;
    snprintf(name, sizeof name, "signal x%u", beeps);
    prefill();
    audio_out_start(44100u);
    return true;
}
bool player_alerting(void) { return source == SRC_ALERT; }

bool player_pattern(const player_note_t *seq, unsigned count, bool loop, const char *label) {
    player_stop();
    if (!seq || !count) return false;
    for (unsigned i = 0; i < 256; ++i) sine[i] = (int16_t)(sinf(6.2831853f * (float)i / 256.0f) * 24000.0f);
    notes = seq; note_count = count; note_index = 0; notes_loop = loop; phase = 0;
    note_begin();
    source = SRC_PATTERN;
    snprintf(name, sizeof name, "%s", label ? label : "pattern");
    prefill();
    audio_out_start(44100u);
    return true;
}
bool player_pattern_playing(void) { return source == SRC_PATTERN; }

bool player_mp3(const char *path) {
    player_stop();
    if (!sd_fat32_open_read(path)) { printf("[MP3] cannot open %s (run sd; 8.3 names like 08/001.mp3)\n", path); return false; }
    io.seek = io_seek; io.read = io_read; io.user_data = NULL;
    uint64_t t0 = time_us_64();
    int rc = helix_mp3_init(&decoder, &io);
    if (rc) { printf("[MP3] Helix init failed rc=%d\n", rc); sd_fat32_close_read(); return false; }
    decoder_open = true;
    uint32_t rate = helix_mp3_get_sample_rate(&decoder);
    if (rate < 8000 || rate > 48000) { printf("[MP3] unsupported rate %lu\n", (unsigned long)rate); player_stop(); return false; }
    source = SRC_MP3;
    snprintf(name, sizeof name, "%s", path);
    decode_us = time_us_64() - t0; decode_frames = 0; short_reads = 0;
    prefill();
    audio_out_start(rate);
    printf("[MP3] playing %s: %lu Hz, %lu bit/s, volume %u %%, init %llu us\n", path, (unsigned long)rate,
           (unsigned long)helix_mp3_get_bitrate(&decoder), audio_out_get_volume(), (unsigned long long)decode_us);
    return true;
}

// Pause keeps the decoder and the file position; the few queued blocks (about 0.14 s) are dropped.
bool player_pause(void) {
    if (source != SRC_MP3 || paused) return false;
    audio_out_stop();
    paused = true;
    return true;
}
bool player_resume(void) {
    if (source != SRC_MP3 || !paused) return false;
    paused = false;
    uint32_t rate = helix_mp3_get_sample_rate(&decoder);
    prefill();
    audio_out_start(rate);
    return true;
}
bool player_paused(void) { return paused; }
uint32_t player_position_s(void) {
    if (source != SRC_MP3) return 0;
    uint32_t rate = helix_mp3_get_sample_rate(&decoder);
    return rate ? (uint32_t)(decode_frames / rate) : 0;
}

void player_stop(void) {
    bool was = source != SRC_NONE;
    paused = false;
    audio_out_stop();
    if (decoder_open) { helix_mp3_deinit(&decoder); sd_fat32_close_read(); decoder_open = false; }
    if (was) { player_report(); puts("[I2S] stopped"); }
    source = SRC_NONE;
    name[0] = 0;
}

void player_service(void) {
    uint64_t now = time_us_64();
    if (last_service_us && source != SRC_NONE) {
        uint32_t gap = (uint32_t)(now - last_service_us);
        if (gap > max_gap_us) max_gap_us = gap;
    }
    last_service_us = now;
    if (source == SRC_NONE || paused) return;
    uint32_t *b = audio_out_acquire();
    if (!b) return;
    bool ok = source == SRC_MP3 ? fill_mp3(b) : source == SRC_PATTERN ? fill_pattern(b) : fill_tone(b);
    if (ok) { audio_out_commit(); return; }
    // End of file: let the queue drain, then stop.
    if (!audio_out_queued()) { printf("[I2S] end of %s\n", name); player_stop(); }
}

bool player_active(void) { return source != SRC_NONE; }
const char *player_source(void) { return name; }
uint32_t player_max_gap_us(void) { return max_gap_us; }

void player_report(void) {
    uint32_t rate = audio_out_rate();
    double seconds = rate ? (double)audio_out_played() * AUDIO_BLOCK_FRAMES / rate : 0;
    printf("[I2S] %s: played %.1f s, underruns %lu blocks, queue %u/%u, longest loop gap %lu us",
           name[0] ? name : "idle", seconds, (unsigned long)audio_out_underruns(), audio_out_queued(), AUDIO_BLOCKS,
           (unsigned long)max_gap_us);
    if (source == SRC_MP3 && decode_frames)
        printf(", decode %.1f %% CPU", 100.0 * (double)decode_us / ((double)decode_frames * 1e6 / rate));
    puts("");
    max_gap_us = 0;
}
