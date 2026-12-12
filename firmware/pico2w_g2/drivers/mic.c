#include "mic.h"
#include <math.h>
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/pio.h"
#include "hardware/sync.h"
#include "audio_out.h"
#include "board.h"
#include "i2s_in.pio.h"

#define MIC_WORDS 512u                   // 256 stereo frames (about 6 ms); two buffers, 4 KB

static PIO pio;
static uint sm, offset;
static int dma_ch = -1;
static uint32_t buf[2][MIC_WORDS];
static volatile unsigned filling;
static volatile bool active;
static uint32_t generation;
// Sums kept by the interrupt (left slot), taken and reset by mic_take()
static volatile uint64_t acc_sq;
static volatile uint32_t acc_n, acc_peak, right_hits, lost;
#define RING 4096u
static int16_t ring[RING];
static volatile uint32_t ring_w, ring_r, ring_lost;
static volatile bool capture;
static int32_t dec_sum; static unsigned dec_n;

static void dma_irq(void) {
    if (dma_ch < 0 || !dma_channel_get_irq1_status((uint)dma_ch)) return;
    dma_channel_acknowledge_irq1((uint)dma_ch);
    unsigned done = filling;
    filling ^= 1u;
    if (active) dma_channel_transfer_to_buffer_now((uint)dma_ch, buf[filling], MIC_WORDS);
    uint64_t sq = 0;
    uint32_t pk = acc_peak, rh = 0;
    for (unsigned i = 0; i < MIC_WORDS; i += 2) {
        int32_t s = (int32_t)buf[done][i] >> 8;           // 24-bit sample, MSB aligned
        int32_t a = s < 0 ? -s : s;
        sq += (uint64_t)((int64_t)s * s) >> 8;            // scaled down: no overflow over seconds
        if ((uint32_t)a > pk) pk = (uint32_t)a;
        int32_t r = (int32_t)buf[done][i + 1] >> 8;
        if (r > 8192 || r < -8192) ++rh;                  // a real signal, not a held bit
        if (capture) {                                     // 44.1 kHz -> 11025 Hz, 16 bits
            dec_sum += s >> 8;
            if (++dec_n == 4u) {
                int32_t v = dec_sum / 4; dec_sum = 0; dec_n = 0;
                ring[ring_w % RING] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
                ++ring_w;
                if (ring_w - ring_r > RING) { ring_r = ring_w - RING; ++ring_lost; }
            }
        }
    }
    acc_sq += sq; acc_n += MIC_WORDS / 2u; acc_peak = pk; right_hits += rh;
}

void mic_init(void) {
    uint off;
    if (!pio_claim_free_sm_and_add_program_for_gpio_range(&i2s_in_program, &pio, &sm, &off, G2_PIN_MIC_SD, 1, true)) {
        puts("[MIC] no free PIO state machine");
        return;
    }
    offset = off;
    i2s_in_program_init(pio, sm, offset, G2_PIN_MIC_SD);
    dma_ch = dma_claim_unused_channel(false);
    if (dma_ch < 0) { puts("[MIC] no free DMA channel"); return; }
    dma_channel_config c = dma_channel_get_default_config((uint)dma_ch);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
    channel_config_set_read_increment(&c, false);
    channel_config_set_write_increment(&c, true);
    channel_config_set_dreq(&c, pio_get_dreq(pio, sm, false));
    dma_channel_configure((uint)dma_ch, &c, buf[0], &pio->rxf[sm], MIC_WORDS, false);
    dma_channel_set_irq1_enabled((uint)dma_ch, true);
    irq_add_shared_handler(DMA_IRQ_1, dma_irq, PICO_SHARED_IRQ_HANDLER_DEFAULT_ORDER_PRIORITY);
    irq_set_enabled(DMA_IRQ_1, true);
}

static void sync_start(void) {               // wait for the next left slot, then fill buffer 0
    dma_channel_abort((uint)dma_ch);
    dma_channel_acknowledge_irq1((uint)dma_ch);
    pio_sm_set_enabled(pio, sm, false);
    pio_sm_clear_fifos(pio, sm);
    pio_sm_restart(pio, sm);
    pio_sm_exec(pio, sm, pio_encode_jmp(offset));
    filling = 0;
    dma_channel_transfer_to_buffer_now((uint)dma_ch, buf[0], MIC_WORDS);
    pio_sm_set_enabled(pio, sm, true);
    generation = audio_out_generation();
}

void mic_start(void) {
    if (dma_ch < 0) return;
    mic_stop();
    if (!audio_out_running()) { audio_out_stop(); audio_out_start(44100u); }   // the microphone needs the clock
    uint32_t irq = save_and_disable_interrupts();
    acc_sq = 0; acc_n = 0; acc_peak = 0; right_hits = 0; lost = 0;
    restore_interrupts(irq);
    active = true;
    sync_start();
    printf("[MIC] on at %lu Hz (data GP4, left slot)\n", (unsigned long)audio_out_rate());
}

void mic_stop(void) {
    if (!active) return;
    active = false;
    dma_channel_abort((uint)dma_ch);
    dma_channel_acknowledge_irq1((uint)dma_ch);
    pio_sm_set_enabled(pio, sm, false);
    puts("[MIC] off");
}

bool mic_active(void) { return active; }
void mic_capture(bool on) {
    uint32_t irq = save_and_disable_interrupts();
    capture = on; ring_r = ring_w; ring_lost = 0; dec_sum = 0; dec_n = 0;
    restore_interrupts(irq);
}
uint32_t mic_capture_lost(void) { return ring_lost; }
unsigned mic_read(int16_t *out, unsigned max) {
    unsigned n = 0;
    while (n < max) {
        uint32_t irq = save_and_disable_interrupts();
        bool have = ring_r != ring_w;
        int16_t v = have ? ring[ring_r % RING] : 0;
        if (have) ++ring_r;
        restore_interrupts(irq);
        if (!have) break;
        out[n++] = v;
    }
    return n;
}
uint32_t mic_lost(void) { return lost; }
bool mic_right_slot(void) { return right_hits > 0; }

void mic_service(void) {
    if (!active) return;
    // A sound start or stop restarts or stops the shared clock: keep it running, re-align to it.
    if (!audio_out_running()) { audio_out_stop(); audio_out_start(44100u); }
    if (generation != audio_out_generation()) sync_start();
}

static float dbfs(double v) { return v > 0 ? (float)(20.0 * log10(v / 8388608.0)) : -120.0f; }

bool mic_take(float *rms_db, float *peak_db, uint32_t *samples) {
    uint32_t irq = save_and_disable_interrupts();
    uint64_t sq = acc_sq; uint32_t n = acc_n, pk = acc_peak;
    acc_sq = 0; acc_n = 0; acc_peak = 0;
    restore_interrupts(irq);
    if (samples) *samples = n;
    if (!n) { *rms_db = *peak_db = -120.0f; return false; }
    *rms_db = dbfs(sqrt((double)sq * 256.0 / n));
    *peak_db = dbfs(pk);
    return true;
}
