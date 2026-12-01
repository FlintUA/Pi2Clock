#include "audio_out.h"
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/sync.h"
#include "hardware/pio.h"
#include "i2s_out.pio.h"

#include "board.h"
#define PIN_BCLK G2_PIN_I2S_BCLK   // LRCLK is BCLK + 1
#define PIN_DIN G2_PIN_I2S_DIN

static PIO pio = pio0;
static uint sm, dma_ch[2];
static uint32_t blocks[AUDIO_BLOCKS][AUDIO_BLOCK_FRAMES * 2];
static uint32_t silence[AUDIO_BLOCK_FRAMES * 2];
// Two DMA channels chained to each other (0.6.4): when one finishes, the hardware starts the other
// at once, and the interrupt only prepares the finished channel for the block after next. 0.6.3 and
// earlier restarted a single channel from the interrupt; when that interrupt was late (Wi-Fi, card,
// display) the PIO ran out of data for a moment and the I2S clocks paused - a click.
static volatile unsigned head, tail, next, count, avail;   // head: next to fill, tail: oldest not played,
                                                           // next: next to hand to the DMA
static volatile int ch_block[2];                            // block a channel plays, -1 = silence
static volatile uint32_t underruns, played;
static volatile bool running;
static uint32_t rate, generation;
static unsigned volume = 30;
static int32_t gain = 9830;                     // 30 % in Q15

// An underrun is a gap inside the sound: silence followed by more data (0.6.4). The silence after the
// last block of a file is the normal end and no longer counted.
static volatile bool silent_gap;
static void assign(unsigned c) {                // program channel c (not started) with the next block
    if (avail) {
        if (silent_gap && played) ++underruns;
        silent_gap = false;
        ch_block[c] = (int)next;
        dma_channel_set_read_addr(dma_ch[c], blocks[next], false);
        next = (next + 1u) % AUDIO_BLOCKS;
        --avail;
    } else {
        ch_block[c] = -1;
        silent_gap = true;
        dma_channel_set_read_addr(dma_ch[c], silence, false);
    }
    dma_channel_set_trans_count(dma_ch[c], AUDIO_BLOCK_FRAMES * 2, false);
}

static void dma_irq(void) {
    for (unsigned c = 0; c < 2; ++c) {
        if (!dma_channel_get_irq0_status(dma_ch[c])) continue;
        dma_channel_acknowledge_irq0(dma_ch[c]);
        if (ch_block[c] >= 0) { tail = (tail + 1u) % AUDIO_BLOCKS; --count; ++played; }
        if (running) assign(c);
    }
}

void audio_out_init(void) {
    sm = pio_claim_unused_sm(pio, true);
    uint offset = pio_add_program(pio, &i2s_out_program);
    i2s_out_program_init(pio, sm, offset, PIN_DIN, PIN_BCLK);
    dma_ch[0] = dma_claim_unused_channel(true);
    dma_ch[1] = dma_claim_unused_channel(true);
    for (unsigned c = 0; c < 2; ++c) {
        dma_channel_config cfg = dma_channel_get_default_config(dma_ch[c]);
        channel_config_set_transfer_data_size(&cfg, DMA_SIZE_32);
        channel_config_set_read_increment(&cfg, true);
        channel_config_set_write_increment(&cfg, false);
        channel_config_set_dreq(&cfg, pio_get_dreq(pio, sm, true));
        channel_config_set_chain_to(&cfg, dma_ch[c ^ 1u]);
        dma_channel_configure(dma_ch[c], &cfg, &pio->txf[sm], silence, AUDIO_BLOCK_FRAMES * 2, false);
        dma_channel_set_irq0_enabled(dma_ch[c], true);
    }
    irq_add_shared_handler(DMA_IRQ_0, dma_irq, PICO_SHARED_IRQ_HANDLER_DEFAULT_ORDER_PRIORITY);
    irq_set_priority(DMA_IRQ_0, PICO_HIGHEST_IRQ_PRIORITY);   // a block is 23 ms: plenty, but be first
    irq_set_enabled(DMA_IRQ_0, true);
}

void audio_out_start(uint32_t sample_rate) {
    // Call audio_out_stop() first, prefill blocks, then start: no initial underrun.
    rate = sample_rate;
    i2s_out_set_rate(pio, sm, sample_rate);
    underruns = played = 0;
    silent_gap = false;
    ++generation;
    uint32_t irq = save_and_disable_interrupts();
    running = true;
    assign(0);
    assign(1);
    restore_interrupts(irq);
    pio_sm_set_enabled(pio, sm, true);
    dma_channel_start(dma_ch[0]);
}

void audio_out_stop(void) {
    running = false;
    // Stop both chained channels: clear their enables first so an abort cannot trigger the other.
    for (unsigned c = 0; c < 2; ++c) hw_clear_bits(&dma_hw->ch[dma_ch[c]].al1_ctrl, DMA_CH0_CTRL_TRIG_EN_BITS);
    dma_channel_abort(dma_ch[0]);
    dma_channel_abort(dma_ch[1]);
    for (unsigned c = 0; c < 2; ++c) {
        dma_channel_acknowledge_irq0(dma_ch[c]);
        hw_set_bits(&dma_hw->ch[dma_ch[c]].al1_ctrl, DMA_CH0_CTRL_TRIG_EN_BITS);
        ch_block[c] = -1;
    }
    pio_sm_set_enabled(pio, sm, false);
    pio_sm_clear_fifos(pio, sm);
    head = tail = next = count = avail = 0;
}

bool audio_out_running(void) { return running; }
uint32_t audio_out_generation(void) { return generation; }
uint32_t audio_out_rate(void) { return rate; }

uint32_t *audio_out_acquire(void) { return count < AUDIO_BLOCKS ? blocks[head] : NULL; }
void audio_out_commit(void) {
    head = (head + 1u) % AUDIO_BLOCKS;
    uint32_t irq = save_and_disable_interrupts();
    ++count; ++avail;
    restore_interrupts(irq);
}
unsigned audio_out_queued(void) { return count; }
uint32_t audio_out_underruns(void) { return underruns; }
uint32_t audio_out_played(void) { return played; }
void audio_out_volume(unsigned percent) {
    volume = percent > 100 ? 100 : percent;
    gain = (int32_t)(volume * 32767u / 100u);
}
unsigned audio_out_get_volume(void) { return volume; }
int32_t audio_out_gain_q15(void) { return gain; }
