#include "mic.h"
#include <math.h>
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/pio.h"
#include "hardware/sync.h"
#include "audio_out.h"
#include "player.h"
#include "i2s_in.pio.h"

#define PIN_MIC_SD 4
#define MIC_WORDS 2048u                  // 1024 stereo frames per buffer (about 23 ms)

static PIO pio = pio0;
static uint sm, offset, dma_ch;
static uint32_t buf[2][MIC_WORDS];
static volatile unsigned filling, ready_mask;
static volatile uint32_t overruns;
static bool active;
static uint32_t clock_generation;
static uint64_t until_us, next_print_us;
static double sum_sq; static uint32_t count; static int32_t peak; static uint32_t right_nonzero;
static float level = -120.0f, peak_db = -120.0f;

static void dma_irq(void) {
    if (!dma_channel_get_irq1_status(dma_ch)) return;
    dma_channel_acknowledge_irq1(dma_ch);
    unsigned done = filling;
    if (ready_mask & (1u << done)) ++overruns;   // main loop did not take the previous one
    ready_mask |= 1u << done;
    filling ^= 1u;
    if (active) dma_channel_transfer_to_buffer_now(dma_ch, buf[filling], MIC_WORDS);
}

void mic_init(void) {
    sm = pio_claim_unused_sm(pio, true);
    offset = pio_add_program(pio, &i2s_in_program);
    i2s_in_program_init(pio, sm, offset, PIN_MIC_SD);
    dma_ch = dma_claim_unused_channel(true);
    dma_channel_config c = dma_channel_get_default_config(dma_ch);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
    channel_config_set_read_increment(&c, false);
    channel_config_set_write_increment(&c, true);
    channel_config_set_dreq(&c, pio_get_dreq(pio, sm, false));
    dma_channel_configure(dma_ch, &c, buf[0], &pio->rxf[sm], MIC_WORDS, false);
    dma_channel_set_irq1_enabled(dma_ch, true);
    irq_set_exclusive_handler(DMA_IRQ_1, dma_irq);
    irq_set_enabled(DMA_IRQ_1, true);
}

static void resync(void) {
    dma_channel_abort(dma_ch);
    dma_channel_acknowledge_irq1(dma_ch);
    pio_sm_set_enabled(pio, sm, false);
    pio_sm_clear_fifos(pio, sm);
    pio_sm_restart(pio, sm);
    pio_sm_exec(pio, sm, pio_encode_jmp(offset));   // wait for the next left slot again
    filling = 0; ready_mask = 0;
    dma_channel_transfer_to_buffer_now(dma_ch, buf[0], MIC_WORDS);
    pio_sm_set_enabled(pio, sm, true);
    clock_generation = audio_out_generation();
}

void mic_start(unsigned seconds) {
    mic_stop();
    if (!audio_out_running()) {           // the microphone needs the I2S clock
        audio_out_stop();
        audio_out_start(44100u);
    }
    pio_sm_set_enabled(pio, sm, false);
    pio_sm_clear_fifos(pio, sm);
    pio_sm_restart(pio, sm);
    pio_sm_exec(pio, sm, pio_encode_jmp(offset));   // re-synchronise to LRCLK
    filling = 0; ready_mask = 0; overruns = 0;
    sum_sq = 0; count = 0; peak = 0; right_nonzero = 0;
    active = true;
    dma_channel_transfer_to_buffer_now(dma_ch, buf[0], MIC_WORDS);
    pio_sm_set_enabled(pio, sm, true);
    clock_generation = audio_out_generation();
    until_us = time_us_64() + (uint64_t)(seconds ? seconds : 10u) * 1000000u;
    next_print_us = time_us_64() + 500000u;
    printf("[MIC] level meter for %u s at %lu Hz (data GP4, L/R pin to GND = left slot)\n",
           seconds ? seconds : 10u, (unsigned long)audio_out_rate());
}

void mic_stop(void) {
    if (!active) return;
    active = false;
    dma_channel_abort(dma_ch);
    dma_channel_acknowledge_irq1(dma_ch);
    pio_sm_set_enabled(pio, sm, false);
    if (!player_active()) audio_out_stop();   // stop the silent clock started for the microphone
    printf("[MIC] stopped, %lu buffers lost\n", (unsigned long)overruns);
}

bool mic_active(void) { return active; }
float mic_level_dbfs(void) { return level; }
float mic_peak_dbfs(void) { return peak_db; }

static float dbfs(double v) { return v > 0 ? (float)(20.0 * log10(v / 8388608.0)) : -120.0f; }

void mic_service(void) {
    if (!active) return;
    // A player start/stop restarts or stops the shared clock: keep it running, re-align.
    if (!audio_out_running()) { audio_out_stop(); audio_out_start(44100u); }
    if (clock_generation != audio_out_generation()) { resync(); return; }
    for (unsigned b = 0; b < 2; ++b) {
        if (!(ready_mask & (1u << b))) continue;
        for (unsigned i = 0; i < MIC_WORDS; i += 2) {
            int32_t s = (int32_t)buf[b][i] >> 8;          // left slot: 24-bit sample, MSB aligned
            sum_sq += (double)s * s; ++count;
            int32_t a = s < 0 ? -s : s;
            if (a > peak) peak = a;
            // Right slot should stay empty (L/R = GND). A floating line keeps the last bit for a while,
            // so only count a real signal (above about -60 dBFS), not single held bits.
            int32_t r = (int32_t)buf[b][i + 1] >> 8;
            if (r > 8192 || r < -8192) ++right_nonzero;
        }
        uint32_t irq = save_and_disable_interrupts();
        ready_mask &= ~(1u << b);
        restore_interrupts(irq);
    }
    uint64_t now = time_us_64();
    if (now >= next_print_us && count) {
        next_print_us = now + 500000u;
        level = dbfs(sqrt(sum_sq / count));
        peak_db = dbfs(peak);
        printf("[MIC] RMS %6.1f dBFS  peak %6.1f dBFS  (%lu samples%s)\n", level, peak_db, (unsigned long)count,
               right_nonzero ? ", data also in the right slot: check L/R pin" : "");
        sum_sq = 0; count = 0; peak = 0; right_nonzero = 0;
    }
    if (now >= until_us) mic_stop();
}
