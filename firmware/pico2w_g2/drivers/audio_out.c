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
static uint sm, dma_ch;
static uint32_t blocks[AUDIO_BLOCKS][AUDIO_BLOCK_FRAMES * 2];
static uint32_t silence[AUDIO_BLOCK_FRAMES * 2];
static volatile unsigned head, tail, count;   // head: next to fill, tail: next to play
static volatile bool playing_block;           // the DMA is playing blocks[tail] (not silence)
static volatile uint32_t underruns, played;
static volatile bool running;
static uint32_t rate, generation;
static unsigned volume = 30;
static int32_t gain = 9830;                     // 30 % in Q15

static void start_next(void) {
    if (count) {
        playing_block = true;
        dma_channel_set_read_addr(dma_ch, blocks[tail], false);
    } else {
        playing_block = false;
        ++underruns;
        dma_channel_set_read_addr(dma_ch, silence, false);
    }
    dma_channel_set_trans_count(dma_ch, AUDIO_BLOCK_FRAMES * 2, true);
}

static void dma_irq(void) {
    if (!dma_channel_get_irq0_status(dma_ch)) return;
    dma_channel_acknowledge_irq0(dma_ch);
    if (playing_block) { tail = (tail + 1u) % AUDIO_BLOCKS; --count; ++played; }
    if (running) start_next();
}

void audio_out_init(void) {
    sm = pio_claim_unused_sm(pio, true);
    uint offset = pio_add_program(pio, &i2s_out_program);
    i2s_out_program_init(pio, sm, offset, PIN_DIN, PIN_BCLK);
    dma_ch = dma_claim_unused_channel(true);
    dma_channel_config c = dma_channel_get_default_config(dma_ch);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
    channel_config_set_read_increment(&c, true);
    channel_config_set_write_increment(&c, false);
    channel_config_set_dreq(&c, pio_get_dreq(pio, sm, true));
    dma_channel_configure(dma_ch, &c, &pio->txf[sm], silence, AUDIO_BLOCK_FRAMES * 2, false);
    dma_channel_set_irq0_enabled(dma_ch, true);
    irq_add_shared_handler(DMA_IRQ_0, dma_irq, PICO_SHARED_IRQ_HANDLER_DEFAULT_ORDER_PRIORITY);
    irq_set_enabled(DMA_IRQ_0, true);
}

void audio_out_start(uint32_t sample_rate) {
    // Call audio_out_stop() first, prefill blocks, then start: no initial underrun.
    rate = sample_rate;
    i2s_out_set_rate(pio, sm, sample_rate);
    underruns = played = 0;
    ++generation;
    running = true;
    pio_sm_set_enabled(pio, sm, true);
    start_next();
}

void audio_out_stop(void) {
    running = false;
    dma_channel_abort(dma_ch);
    dma_channel_acknowledge_irq0(dma_ch);
    pio_sm_set_enabled(pio, sm, false);
    pio_sm_clear_fifos(pio, sm);
    head = tail = count = 0;
    playing_block = false;
}

bool audio_out_running(void) { return running; }
uint32_t audio_out_generation(void) { return generation; }
uint32_t audio_out_rate(void) { return rate; }

uint32_t *audio_out_acquire(void) { return count < AUDIO_BLOCKS ? blocks[head] : NULL; }
void audio_out_commit(void) {
    head = (head + 1u) % AUDIO_BLOCKS;
    uint32_t irq = save_and_disable_interrupts();
    ++count;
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
