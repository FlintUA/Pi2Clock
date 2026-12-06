#include "player.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
#include "audio_out.h"
#include "card.h"
#include "sd_spi.h"
#include "helix_mp3.h"
#ifdef G2_ENABLE_BT
#include "pcm_ring.h"
#include "clock_a2dp_control.h"
#endif

static enum { SRC_NONE, SRC_TONE, SRC_MP3, SRC_ALERT, SRC_PATTERN, SRC_WAV, SRC_BELL } source;
static const player_note_t *notes;
static unsigned note_count, note_index;
static uint32_t note_pos, note_len;          // samples into / length of the current note
static bool notes_loop;
static uint32_t alert_pos, alert_period, alert_beeps;   // in samples
static char name[128];                       // source description; music: the whole path (0.7.0)
static int16_t sine[256];
static uint32_t phase, phase_step;          // 24.8 fixed point index into sine[]
static helix_mp3_t decoder;
static helix_mp3_io_t io;
static bool decoder_open, paused;
static int16_t pcm[AUDIO_BLOCK_FRAMES * 2];
static uint64_t decode_us, decode_frames, last_service_us;
static uint32_t max_gap_us, short_reads;
static uint32_t perf_underruns;                // I2S underruns of finished sounds since the last `perf` (0.13.4)
// WAV (PCM 16-bit, mono or stereo, 8-48 kHz) from the card, 0.6.0
static uint32_t wav_left, wav_rate;          // bytes of sample data left
static uint32_t wav_data_start, wav_data_len;   // the data chunk of the open file (0.9.7: resume)
static uint32_t mp3_data_start;              // file offset of the first MP3 frame after the ID3 tag
static player_mark_t start_mark;             // player_start_at(): where the next MP3/WAV start begins
static player_mark_t lost_mark;              // where a sound stopped because the speaker went away
static uint32_t lost_id;                     // ... and its player_id()
static unsigned wav_channels;
// Built-in bell strikes (0.6.0): partials of a church-bell-like tone with exponential decay
#define BELL_PARTIALS 5
static unsigned bell_left;                   // strikes still to start
static uint32_t bell_pos, bell_interval;     // samples into the current strike / between strikes
static float bell_amp[BELL_PARTIALS], bell_decay[BELL_PARTIALS];
static uint32_t bell_phase[BELL_PARTIALS], bell_step[BELL_PARTIALS];

static int io_seek(void *ctx, int offset) { (void)ctx; return offset >= 0 && card_seek((uint32_t)offset) ? 0 : -1; }
static size_t io_read(void *ctx, void *data, size_t bytes) { (void)ctx; return card_read(data, bytes); }

// Output (0.9.0): the I2S amplifier or, when routed and a speaker streams at 44.1 kHz, the PCM ring the
// Bluetooth A2DP sender reads (firmware/common/audio/pcm_ring). The choice is made when a sound starts.
static bool want_bt, force_bt, out_bt;      // want: set by the caller before each start (0.9.1 routes per event)
static int32_t gain(void) { return out_bt ? 32767 : audio_out_gain_q15(); }   // Bluetooth: the speaker sets the volume

static bool fill_tone(uint32_t *block) {
    int32_t g = gain();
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
    int32_t g = gain();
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
    int32_t g = gain();
    for (size_t i = 0; i < AUDIO_BLOCK_FRAMES; ++i)
        audio_set(block, (unsigned)i, i < n ? pcm[2 * i] : 0, i < n ? pcm[2 * i + 1] : 0, g);
    return true;
}

static bool wav_open(const char *path, bool quiet);
static player_chain_fn chain;

// Reads the next whole frames of the WAV data; at the end of a file the chain supplies the next file
// of the same format, so the sound continues without a gap (repeated strikes, later speech tokens).
static size_t wav_read_frames(int16_t *dst, size_t frames) {
    size_t done = 0;
    while (done < frames) {
        if (!wav_left) {
            char next[96];               // voice tokens: PI2CLOCK/voices/ru-RU/female_01/tokens/...  (0.13.0)
            uint32_t rate = wav_rate;
            unsigned ch = wav_channels;
            bool ok = false;
            while (chain && chain(next, sizeof next)) {
                if (wav_open(next, false) && wav_rate == rate && wav_channels == ch) { ok = true; break; }
                wav_left = 0; wav_rate = rate; wav_channels = ch;   // other format: skip that file
            }
            if (!ok) break;
            printf("[WAV] then %s\n", next);
        }
        size_t frame_bytes = wav_channels * 2u, want = (frames - done) * frame_bytes;
        if (want > wav_left) want = wav_left - wav_left % frame_bytes;
        if (!want) { wav_left = 0; continue; }
        size_t got = card_read(dst + done * wav_channels, want);
        got -= got % frame_bytes;
        wav_left = got < want ? 0 : wav_left - (uint32_t)got;   // a short read ends the file
        done += got / frame_bytes;
    }
    return done;
}

static bool fill_wav(uint32_t *block) {
    size_t frames = wav_read_frames(pcm, AUDIO_BLOCK_FRAMES);
    if (!frames) return false;
    if (frames < AUDIO_BLOCK_FRAMES) ++short_reads;
    decode_frames += frames;
    int32_t g = gain();
    for (size_t i = 0; i < AUDIO_BLOCK_FRAMES; ++i) {
        int16_t l = 0, r = 0;
        if (i < frames) { l = pcm[i * wav_channels]; r = wav_channels == 2 ? pcm[i * 2 + 1] : l; }
        audio_set(block, (unsigned)i, l, r, g);
    }
    return true;
}

static void bell_strike(void) {
    // hum, prime, minor third, fifth, octave of a bell around 520 Hz; higher partials die faster
    static const float ratio[BELL_PARTIALS] = {0.5f, 1.0f, 1.19f, 1.5f, 2.0f};
    static const float level[BELL_PARTIALS] = {0.28f, 0.4f, 0.24f, 0.14f, 0.18f};   // sum 1.24: no clipping
    static const float seconds[BELL_PARTIALS] = {2.6f, 1.8f, 1.2f, 0.9f, 0.7f};   // time to -60 dB
    for (unsigned k = 0; k < BELL_PARTIALS; ++k) {
        bell_amp[k] = level[k];
        bell_decay[k] = powf(0.001f, 1.0f / (seconds[k] * 44100.0f));
        bell_step[k] = (uint32_t)(520.0f * ratio[k] * 256.0f * 256.0f / 44100.0f);
        bell_phase[k] = 0;
    }
    bell_pos = 0;
    --bell_left;
}

static bool fill_bell(uint32_t *block) {
    int32_t g = gain();
    bool sound = false;
    for (unsigned i = 0; i < AUDIO_BLOCK_FRAMES; ++i) {
        if (bell_pos >= bell_interval && bell_left) bell_strike();
        float v = 0;
        for (unsigned k = 0; k < BELL_PARTIALS; ++k) {
            v += bell_amp[k] * (float)sine[(bell_phase[k] >> 8) & 255u];
            bell_phase[k] += bell_step[k];
            bell_amp[k] *= bell_decay[k];
        }
        if (bell_pos < 44u) v *= (float)bell_pos / 44.0f;   // 1 ms attack against a click
        ++bell_pos;
        audio_set(block, i, (int16_t)v, (int16_t)v, g);
        if (bell_amp[0] > 0.0016f) sound = true;
    }
    return sound || bell_left;
}

static bool fill_any(uint32_t *b) {
    switch (source) {
    case SRC_MP3: return fill_mp3(b);
    case SRC_PATTERN: return fill_pattern(b);
    case SRC_WAV: return fill_wav(b);
    case SRC_BELL: return fill_bell(b);
    default: return fill_tone(b);
    }
}

#ifdef G2_ENABLE_BT
// Linear resampling to 44.1 kHz as in G1 (mp3_probe.c), integer phase, no drift across blocks.
#define BT_PREFILL_FRAMES 8192u                  // about 186 ms before the sender starts reading
static uint32_t bt_src_rate, bt_phase;
static int16_t bt_prev_l, bt_prev_r;
static bool bt_first, bt_eof;
static uint32_t bt_block[AUDIO_BLOCK_FRAMES * 2];
static uint32_t bt_pushed;
// A speaker that stopped taking audio without ending the stream (0.9.2: an alarm on a switched-off
// speaker fell silent) is not used again until its stream has ended or a minute has passed.
static bool bt_bad;
static uint64_t bt_bad_us;
bool player_bt_ready(void) {
    bool active = clock_a2dp_stream_active();
    if (bt_bad && (!active || time_us_64() - bt_bad_us > 60000000ull)) bt_bad = false;
    return !bt_bad && active && clock_a2dp_current_rate() == 44100u;
}
static uint32_t bt_seen_consumed;
static uint64_t bt_seen_us;
static bool bt_stalled(void) {                  // the sender has read nothing for 2 s while the ring plays
    uint64_t now = time_us_64();
    uint32_t c = clock_pcm_ring_consumed();
    if (c != bt_seen_consumed || !clock_pcm_ring_active() || clock_pcm_ring_available() == 0u) {
        bt_seen_consumed = c; bt_seen_us = now; return false;
    }
    return now - bt_seen_us > 2000000ull;
}
static void bt_begin(uint32_t rate) {
    clock_pcm_ring_set_active(false);
    clock_pcm_ring_reset();
    bt_src_rate = rate; bt_phase = 0; bt_first = true; bt_eof = false; bt_pushed = 0;
    bt_seen_consumed = clock_pcm_ring_consumed(); bt_seen_us = time_us_64();
}
static bool bt_room(void) {                    // one decoded block, resampled up from 8 kHz at most
    uint32_t need = AUDIO_BLOCK_FRAMES * 44100u / (bt_src_rate ? bt_src_rate : 44100u) + 8u;
    return clock_pcm_ring_free() >= need;
}
static void bt_push_block(const uint32_t *b) {
    for (unsigned i = 0; i < AUDIO_BLOCK_FRAMES; ++i) {
        int16_t l = (int16_t)(b[2 * i] >> 16), r = (int16_t)(b[2 * i + 1] >> 16);
        if (bt_src_rate == 44100u) { if (clock_pcm_ring_push(l, r)) ++bt_pushed; continue; }
        if (bt_first) { bt_prev_l = l; bt_prev_r = r; bt_first = false; continue; }
        while (bt_phase < 44100u) {
            int32_t ol = bt_prev_l + (int32_t)(((int64_t)(l - bt_prev_l) * bt_phase) / 44100);
            int32_t orr = bt_prev_r + (int32_t)(((int64_t)(r - bt_prev_r) * bt_phase) / 44100);
            if (clock_pcm_ring_push((int16_t)ol, (int16_t)orr)) ++bt_pushed;
            bt_phase += bt_src_rate;
        }
        bt_phase -= 44100u;
        bt_prev_l = l; bt_prev_r = r;
    }
}
static void bt_activate(void) {
    if (!clock_pcm_ring_active() && (clock_pcm_ring_available() >= BT_PREFILL_FRAMES || bt_eof)) {
        clock_pcm_ring_set_active(true);
        printf("[BT-OUT] %s: started, %lu frames buffered\n", name, (unsigned long)clock_pcm_ring_available());
    }
}
// Fills the ring; returns false when the source ended (then the ring drains).
static bool bt_fill(unsigned max_blocks) {
    for (unsigned k = 0; k < max_blocks && !bt_eof && bt_room(); ++k) {
        if (!fill_any(bt_block)) { bt_eof = true; clock_pcm_ring_set_eof(true); break; }
        bt_push_block(bt_block);
    }
    bt_activate();
    return !bt_eof;
}
#else
bool player_bt_ready(void) { return false; }
#endif
void player_route_bt(bool on) { want_bt = on; }
void player_force_bt(bool on) { force_bt = on; }
bool player_forced_bt(void) { return force_bt; }
bool player_on_bt(void) { return out_bt; }

static void prefill(void) {
#ifdef G2_ENABLE_BT
    if (out_bt) { bt_fill(64); return; }
#endif
    uint32_t *b;
    while ((b = audio_out_acquire()) != NULL) {
        if (!fill_any(b)) break;
        audio_out_commit();
    }
}

// Every start: choose the output, fill, start (replaces prefill(); audio_out_start(rate)).
// Why the current sound plays where it plays (0.13.4, audit 5/12), for the page.
static player_out_why_t out_why;
static uint32_t out_why_rate;
player_out_why_t player_out_why(uint32_t *speaker_rate) { if (speaker_rate) *speaker_rate = out_why_rate; return out_why; }

static void out_start(uint32_t rate) {
#ifdef G2_ENABLE_BT
    out_bt = (want_bt || force_bt) && player_bt_ready();
    out_why_rate = clock_a2dp_current_rate();
    out_why = out_bt ? PLAYER_OUT_SPEAKER : !(want_bt || force_bt) ? PLAYER_OUT_ROUTE :
              bt_bad ? PLAYER_OUT_STALLED : !clock_a2dp_stream_active() ? PLAYER_OUT_NO_SPEAKER :
              out_why_rate != 44100u ? PLAYER_OUT_RATE : PLAYER_OUT_NO_SPEAKER;
    want_bt = false;                            // one start only: clicks and beeps stay on the clock
    if (out_bt) { bt_begin(rate); bt_fill(64); printf("[BT-OUT] %s at %lu Hz to the speaker\n", name, (unsigned long)rate); return; }
#else
    out_why = PLAYER_OUT_ROUTE;
#endif
    out_bt = false;
    prefill();
    audio_out_start(rate);
}

bool player_tone(unsigned hz, uint32_t sample_rate) {
    player_stop();
    if (hz < 20 || hz > 20000) return false;
    for (unsigned i = 0; i < 256; ++i) sine[i] = (int16_t)(sinf(6.2831853f * (float)i / 256.0f) * 24000.0f);
    phase = 0;
    phase_step = (uint32_t)((uint64_t)hz * 256u * 256u / sample_rate);
    source = SRC_TONE;
    snprintf(name, sizeof name, "tone %u Hz", hz);
    out_start(sample_rate);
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
    out_start(44100u);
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
    out_start(44100u);
    return true;
}
bool player_pattern_playing(void) { return source == SRC_PATTERN; }

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

// WAV: RIFF chunks are walked until "data"; "fmt " must say PCM (or extensible PCM) 16-bit, 1 or 2
// channels, 8-48 kHz. Other chunks (LIST, markers from audio editors) are skipped. Leaves the file
// positioned at the samples with wav_left, wav_rate and wav_channels set.
static bool wav_open(const char *path, bool quiet) {
    wav_left = 0;
    if (!card_open(path)) return false;
    uint8_t h[24];
    bool fmt_ok = false;
    if (card_read(h, 12) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) goto bad;
    for (uint32_t pos = 12; pos + 8 <= card_size();) {
        if (!card_seek(pos) || card_read(h, 8) != 8) goto bad;
        uint32_t len = le32(h + 4);
        if (!memcmp(h, "fmt ", 4)) {
            if (len < 16 || card_read(h, 16) != 16) goto bad;
            uint16_t format = le16(h), channels = le16(h + 2), bits = le16(h + 14);
            uint32_t rate = le32(h + 4);
            fmt_ok = (format == 1 || format == 0xFFFE) && bits == 16 && (channels == 1 || channels == 2) &&
                     rate >= 8000 && rate <= 48000;
            if (!fmt_ok) {
                printf("[WAV] %s: format %u, %u ch, %u bit, %lu Hz not supported (PCM 16-bit)\n", path, format, channels, bits,
                       (unsigned long)rate);
                card_close();
                return false;
            }
            wav_rate = rate; wav_channels = channels;
        } else if (!memcmp(h, "data", 4)) {
            if (!fmt_ok) goto bad;
            uint32_t avail = card_size() - (pos + 8);
            wav_left = len < avail ? len : avail;
            wav_data_start = pos + 8; wav_data_len = wav_left;
            return true;
        }
        pos += 8u + len + (len & 1u);                       // chunks are padded to even sizes
    }
bad:
    if (!quiet) printf("[WAV] %s: not a playable WAV file\n", path);
    card_close();
    return false;
}

// A missing file returns false quietly so the caller can fall back to a built-in sound.
// With a chain: attached before the first samples are read (0.13.2, audit 11). The speaker start reads up
// to ~372 ms at once; a shorter first word used to end the sound there, before the chain existed.
bool player_wav_chain(const char *path, player_chain_fn next) {
    player_mark_t at = start_mark;
    start_mark.valid = false;
    player_stop();
    if (!wav_open(path, true)) return false;
    chain = next;
    if (at.valid && at.offset >= wav_data_start && at.offset < wav_data_start + wav_data_len && card_seek(at.offset)) {
        wav_left = wav_data_start + wav_data_len - at.offset;
        printf("[WAV] resume at %lu s\n", (unsigned long)(at.frames / (wav_rate ? wav_rate : 1u)));
    }
    source = SRC_WAV;
    snprintf(name, sizeof name, "%s", strrchr(path, '/') ? strrchr(path, '/') + 1 : path);
    decode_frames = at.valid && wav_left < wav_data_len ? at.frames : 0; short_reads = 0;
    printf("[WAV] playing %s: %lu Hz, %u ch, %lu ms, volume %u %%\n", path, (unsigned long)wav_rate, wav_channels,
           (unsigned long)((uint64_t)wav_left * 1000u / (wav_rate * wav_channels * 2u)), audio_out_get_volume());
    out_start(wav_rate);
    return true;
}
bool player_wav(const char *path) { return player_wav_chain(path, NULL); }
void player_set_chain(player_chain_fn next) { chain = next; }

// Diagnosis (0.6.3, crackle in strikes): reads the samples twice and reports read speed, whether both
// reads agree (CRC), the peak, clipped samples and sudden jumps between neighbouring samples (clicks
// in the data as the clock reads it). Compare with the same file analysed on a PC.
static uint32_t crc_update(uint32_t c, const uint8_t *b, size_t n) {
    while (n--) { c ^= *b++; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & -(c & 1u)); }
    return c;
}
bool player_wav_check(const char *path) {
    player_stop();
    uint32_t crc[2] = {0, 0};
    for (int pass = 0; pass < 2; ++pass) {
        if (!wav_open(path, false)) { printf("[WAV-CHECK] cannot open %s\n", path); return false; }
        uint32_t total = wav_left, c = 0xFFFFFFFFu, clipped = 0, jumps = 0, worst_at = 0;
        int peak = 0, worst = 0, prev[2] = {0, 0};
        uint64_t t0 = time_us_64(), frame = 0;
        while (wav_left) {
            size_t want = sizeof pcm < wav_left ? sizeof pcm : wav_left;
            want -= want % (wav_channels * 2u);
            if (!want) break;
            size_t got = card_read(pcm, want);
            if (got != want) { printf("[WAV-CHECK] short read at %lu\n", (unsigned long)(total - wav_left)); break; }
            wav_left -= (uint32_t)got;
            c = crc_update(c, (const uint8_t *)pcm, got);
            if (pass) continue;
            for (size_t i = 0; i < got / 2; ++i) {
                int v = pcm[i], ch = (int)(i % wav_channels), a = v < 0 ? -v : v, d = v - prev[ch];
                if (a > peak) peak = a;
                if (a >= 32767) ++clipped;
                if (d < 0) d = -d;
                // a high, loud beep has steps of this size too: meaningful for strikes and music only
                if (frame && d > 12000) { ++jumps; if (d > worst) { worst = d; worst_at = (uint32_t)(frame * 1000u / wav_rate); } }
                prev[ch] = v;
                if (ch == (int)wav_channels - 1) ++frame;
            }
        }
        uint32_t us = (uint32_t)(time_us_64() - t0);
        crc[pass] = ~c;
        if (!pass)
            printf("[WAV-CHECK] %s: %lu Hz, %u ch, %lu bytes, read %lu KB/s (needs %lu), peak %d (%.1f dBFS), clipped %lu, "
                   "jumps >12000: %lu (largest %d at %lu ms)\n", path, (unsigned long)wav_rate, wav_channels, (unsigned long)total,
                   (unsigned long)(us ? (uint64_t)total * 1000u / us : 0), (unsigned long)(wav_rate * wav_channels * 2u / 1000u),
                   peak, peak ? 20.0 * log10((double)peak / 32768.0) : -99.0, (unsigned long)clipped, (unsigned long)jumps, worst,
                   (unsigned long)worst_at);
        card_close();
    }
    printf("[WAV-CHECK] CRC %08lx / %08lx: %s; card CRC errors corrected so far: %lu\n", (unsigned long)crc[0],
           (unsigned long)crc[1], crc[0] == crc[1] ? "both reads agree" : "READS DIFFER (card or bus errors)",
           (unsigned long)sd_spi_crc_errors());
    return true;
}
bool player_wav_playing(void) { return source == SRC_WAV; }

// Built-in bell: `strikes` strikes `interval_ms` apart, the last one rings out.
bool player_bell(unsigned strikes, unsigned interval_ms) {
    player_stop();
    if (!strikes) return false;
    for (unsigned i = 0; i < 256; ++i) sine[i] = (int16_t)(sinf(6.2831853f * (float)i / 256.0f) * 24000.0f);
    bell_left = strikes; bell_interval = interval_ms * 441u / 10u;
    for (unsigned k = 0; k < BELL_PARTIALS; ++k) bell_amp[k] = 0;
    bell_strike();
    source = SRC_BELL;
    snprintf(name, sizeof name, "bell x%u", strikes);
    out_start(44100u);
    return true;
}

// Resume (0.9.7): seek to the saved offset and let the decoder find the next frame; a frame that cannot
// be decoded there (a false sync word) moves on a little, at most eight times, else the track starts over.
static bool mp3_seek_decoder(uint32_t offset) {
    for (unsigned attempt = 0; attempt < 8u; ++attempt, offset += 256u) {
        if (offset >= card_size() || !card_seek(offset)) return false;
        decoder.mp3_buffer_bytes_left = 0;
        decoder.mp3_read_ptr = decoder.mp3_buffer;
        decoder.pcm_samples_left = 0;
        if (helix_mp3_read_pcm_frames_s16(&decoder, pcm, 1)) {
            if (attempt) printf("[MP3] resume: frame found after %u tries\n", attempt + 1u);
            return true;
        }
    }
    return false;
}

bool player_mp3(const char *path) {
    player_mark_t at = start_mark;
    start_mark.valid = false;
    player_stop();
    if (!card_open(path)) { printf("[MP3] cannot open %s\n", path); return false; }
    io.seek = io_seek; io.read = io_read; io.user_data = NULL;
    uint64_t t0 = time_us_64();
    int rc = helix_mp3_init(&decoder, &io);
    if (rc) { printf("[MP3] Helix init failed rc=%d\n", rc); card_close(); return false; }
    decoder_open = true;
    mp3_data_start = card_tell() - (uint32_t)decoder.mp3_buffer_bytes_left;   // roughly: after the first frame
    if (at.valid) printf("[MP3] resume asked at offset %lu (first frame %lu, file %lu)\n", (unsigned long)at.offset,
                         (unsigned long)mp3_data_start, (unsigned long)card_size());
    if (at.valid && at.offset > mp3_data_start) {
        if (mp3_seek_decoder(at.offset)) printf("[MP3] resume at %lu s\n", (unsigned long)(at.frames / helix_mp3_get_sample_rate(&decoder)));
        else {
            puts("[MP3] resume failed: from the start");
            helix_mp3_deinit(&decoder); decoder_open = false;
            if (!card_seek(0) || helix_mp3_init(&decoder, &io)) { card_close(); return false; }
            decoder_open = true;
            at.valid = false;
        }
    }
    uint32_t rate = helix_mp3_get_sample_rate(&decoder);
    if (rate < 8000 || rate > 48000) { printf("[MP3] unsupported rate %lu\n", (unsigned long)rate); player_stop(); return false; }
    source = SRC_MP3;
    snprintf(name, sizeof name, "%s", path);
    decode_us = time_us_64() - t0; decode_frames = at.valid ? at.frames : 0; short_reads = 0;
    out_start(rate);
    printf("[MP3] playing %s: %lu Hz, %lu bit/s, volume %u %%, init %llu us\n", path, (unsigned long)rate,
           (unsigned long)helix_mp3_get_bitrate(&decoder), audio_out_get_volume(), (unsigned long long)decode_us);
    return true;
}

// Pause keeps the decoder and the file position; the few queued blocks (about 0.14 s) are dropped.
bool player_pause(void) {                    // MP3 and WAV (0.7.0: music can be WAV)
    if ((source != SRC_MP3 && source != SRC_WAV) || paused) return false;
#ifdef G2_ENABLE_BT
    if (out_bt) { clock_pcm_ring_set_paused(true); paused = true; return true; }   // the ring keeps its audio
#endif
    audio_out_stop();
    paused = true;
    return true;
}
bool player_resume(void) {
    if ((source != SRC_MP3 && source != SRC_WAV) || !paused) return false;
    paused = false;
#ifdef G2_ENABLE_BT
    if (out_bt) { clock_pcm_ring_set_paused(false); bt_seen_us = time_us_64(); return true; }
#endif
    uint32_t rate = source == SRC_WAV ? wav_rate : helix_mp3_get_sample_rate(&decoder);
    prefill();
    audio_out_start(rate);
    return true;
}
bool player_paused(void) { return paused; }
uint32_t player_position_s(void) {
    if (source != SRC_MP3 && source != SRC_WAV) return 0;
    uint32_t rate = source == SRC_WAV ? wav_rate : helix_mp3_get_sample_rate(&decoder);
    return rate ? (uint32_t)(decode_frames / rate) : 0;
}

bool player_mark(player_mark_t *m) {
    m->valid = false;
    if (source == SRC_MP3 && decoder_open) {
        uint32_t rate = helix_mp3_get_sample_rate(&decoder), back = helix_mp3_get_bitrate(&decoder) / 16u;   // ~0.5 s
        uint32_t pos = card_tell() - (uint32_t)decoder.mp3_buffer_bytes_left;
        m->offset = pos > mp3_data_start + back ? pos - back : mp3_data_start + 1u;
        m->frames = decode_frames > rate / 2u ? decode_frames - rate / 2u : 0;
        m->valid = true;
    } else if (source == SRC_WAV && wav_rate) {
        uint32_t fb = wav_channels * 2u, back = wav_rate / 2u * fb;
        uint32_t used = wav_data_len - wav_left;
        used = used > back ? used - back : 0;
        m->offset = wav_data_start + used - used % fb;
        m->frames = used / fb;
        m->valid = true;
    }
    return m->valid;
}
void player_start_at(const player_mark_t *m) { start_mark = *m; }
bool player_lost_mark(uint32_t id, player_mark_t *m) {
    bool ok = id && id == lost_id && lost_mark.valid;
    if (ok) *m = lost_mark;
    lost_id = 0; lost_mark.valid = false;
    return ok;
}

static uint32_t starts;
void player_stop(void) {
    bool was = source != SRC_NONE;
    bool out_was_bt = out_bt;
#ifdef G2_ENABLE_BT
    if (was && !out_bt) perf_underruns += audio_out_underruns();
#else
    if (was) perf_underruns += audio_out_underruns();
#endif
    ++starts;
    paused = false;
    audio_out_stop();
#ifdef G2_ENABLE_BT
    if (out_bt) {
        clock_pcm_ring_set_active(false);
        clock_pcm_ring_set_paused(false);
        clock_pcm_ring_reset();
        if (was) printf("[BT-OUT] stopped: %lu frames sent, ring underruns %lu\n", (unsigned long)bt_pushed,
                        (unsigned long)clock_pcm_ring_underruns());
    }
    out_bt = false;
#endif
    if (decoder_open) { helix_mp3_deinit(&decoder); card_close(); decoder_open = false; }
    if (source == SRC_WAV) { card_close(); wav_left = 0; }
    chain = NULL;
    last_service_us = 0;                         // the gap count starts with the next sound (0.13.3)
    if (was && !out_was_bt) { player_report(); puts("[I2S] stopped"); }   // the speaker reports itself above (0.13.5)
    else max_gap_us = 0;
    source = SRC_NONE;
    name[0] = 0;
}

// `perf` (0.13.4, audit 10): since the last report, the longest gap between player calls while a sound
// played, the underruns, the lowest fill of the clock's queue and of the speaker ring while data was
// still coming (the drain at the end of a sound does not count).
static uint32_t perf_gap_us, perf_min_ring = UINT32_MAX;
static unsigned perf_min_queue = 99u;
void player_perf(player_perf_t *p, bool reset) {
    p->max_gap_us = perf_gap_us;
#ifdef G2_ENABLE_BT
    p->underruns = perf_underruns + (source != SRC_NONE && !out_bt ? audio_out_underruns() : 0u);
#else
    p->underruns = perf_underruns + (source != SRC_NONE ? audio_out_underruns() : 0u);
#endif
    p->min_queue_blocks = perf_min_queue;
    p->min_ring_frames = perf_min_ring;
    if (reset) { perf_gap_us = 0; perf_underruns = 0; perf_min_queue = 99u; perf_min_ring = UINT32_MAX; }
}

void player_service(void) {
    uint64_t now = time_us_64();
    if (last_service_us && source != SRC_NONE) {
        uint32_t gap = (uint32_t)(now - last_service_us);
        if (gap > max_gap_us) max_gap_us = gap;
        if (gap > perf_gap_us) perf_gap_us = gap;
    }
    last_service_us = now;
    if (source == SRC_NONE || paused) return;
#ifdef G2_ENABLE_BT
    if (out_bt) {
        if (!clock_a2dp_stream_active()) {
            printf("[BT-OUT] speaker lost: %s stops\n", name);
            lost_id = player_id(); player_mark(&lost_mark);   // music goes on from here (0.9.8)
            player_stop();
            return;
        }
        if (bt_stalled()) {
            printf("[BT-OUT] speaker takes no audio for 2 s: %s stops, the clock plays until it is back\n", name);
            out_why = PLAYER_OUT_STALLED;
            bt_bad = true; bt_bad_us = time_us_64();
            lost_id = player_id(); player_mark(&lost_mark);
            player_stop();
            return;
        }
        if (!bt_eof && clock_pcm_ring_available() < perf_min_ring) perf_min_ring = clock_pcm_ring_available();
        if (!bt_fill(3) && clock_pcm_ring_available() == 0u) { printf("[BT-OUT] end of %s\n", name); player_stop(); }
        return;
    }
#endif
    // Up to three blocks per call: a long main-loop pass (an OLED frame takes about 35 ms on the shared
    // bus) must not drain the queue while WAV data is read from the card (0.6.1: one underrun per strike).
    static uint32_t filled_id;                       // the queue is measured only while the sound still has data
    if (filled_id == player_id() && audio_out_queued() < perf_min_queue) perf_min_queue = audio_out_queued();
    bool ended = false;
    for (unsigned k = 0; k < 3 && !ended; ++k) {
        uint32_t *b = audio_out_acquire();
        if (!b) return;                              // queue full
        if (fill_any(b)) audio_out_commit(); else ended = true;
    }
    if (!ended) { filled_id = player_id(); return; }
    filled_id = 0;
    // End of file: let the queue drain, then stop.
    if (!audio_out_queued()) { printf("[I2S] end of %s\n", name); player_stop(); }
}

bool player_active(void) { return source != SRC_NONE; }
// Identity of what plays now: changes with every new start (not with pause/resume) - the music
// player recognises its own track by it, whatever the path length (0.7.0).
uint32_t player_id(void) { return source == SRC_NONE ? 0 : starts; }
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
