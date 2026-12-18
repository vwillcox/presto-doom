#include <string.h>
// The mixer supplies stereo signed PCM. Reuse each finished buffer for DMA
// duty levels on GPIO43 (PWM channel B), then return it to the mixer.
#include "pico/audio.h"
#include "pico/time.h"
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/pwm.h"
#include "bench.h"

static audio_buffer_pool_t *pool;
static audio_buffer_t *playing;
static int channel;
// Bench builds start muted, still mixing so timings match; m toggles it.
int presto_sound_muted = PRESTO_BENCH;
static uint32_t silence = 128u << 16;
#if PRESTO_PIEZO_GAIN
#include "piezo_mix.h"
static struct piezo_filter filter;
static int low_accum;
static unsigned pwm_period;
#endif


static void start_block(void)
{
    playing = get_full_audio_buffer(pool, false);
    if (!playing) presto_bench_underrun();
    dma_channel_config config = dma_get_channel_config(channel);
    channel_config_set_read_increment(&config, playing != NULL);
    dma_channel_set_config(channel, &config, false);
    const void *data = playing ? (const void *)playing->buffer->bytes : &silence;
    dma_channel_set_read_addr(channel, data, false);
    dma_channel_set_trans_count(channel, playing ? playing->sample_count : 128, true);
}

static void speaker_irq(void)
{
    if (!dma_channel_get_irq1_status(channel)) return;
    dma_channel_acknowledge_irq1(channel);
    if (playing) {
        queue_free_audio_buffer(pool, playing);
    }
    start_block();
}

void presto_speaker_init(audio_buffer_pool_t *buffers, unsigned rate)
{
    pool = buffers;
    const unsigned pin = 43;
    unsigned slice = pwm_gpio_to_slice_num(pin);
    pwm_config pwm = pwm_get_default_config();
#if PRESTO_PIEZO_GAIN
    pwm_period = (2 * clock_get_hz(clk_sys) + rate / 2) / rate;
    pwm_config_set_wrap(&pwm, pwm_period - 1);
    silence = (pwm_period / 2) << 16;
    unsigned dreq = pwm_get_dreq(slice);
#else
    pwm_config_set_wrap(&pwm, 255);
    int timer = dma_claim_unused_timer(true);
    dma_timer_set_fraction(timer, 1, (clock_get_hz(clk_sys) + rate / 2) / rate);
    unsigned dreq = dma_get_timer_dreq(timer);
#endif
    pwm_init(slice, &pwm, false);
    pwm_set_gpio_level(pin, silence >> 16);
    gpio_set_function(pin, GPIO_FUNC_PWM);
    pwm_set_enabled(slice, true);

    channel = dma_claim_unused_channel(true);
    dma_channel_config config = dma_channel_get_default_config(channel);
    channel_config_set_dreq(&config, dreq);
    channel_config_set_write_increment(&config, false);
    dma_channel_configure(channel, &config, &pwm_hw->slice[slice].cc, &silence, 0, false);
    irq_add_shared_handler(DMA_IRQ_1, speaker_irq, PICO_SHARED_IRQ_HANDLER_DEFAULT_ORDER_PRIORITY);
    dma_channel_set_irq1_enabled(channel, true);
    irq_set_enabled(DMA_IRQ_1, true);
    start_block();
}

void presto_speaker_queue(audio_buffer_t *buffer)
{
    unsigned written = 0;
    for (unsigned i = 0; i < buffer->sample_count; ++i) {
        int16_t pair[2];
        memcpy(pair, buffer->buffer->bytes + 4 * i, sizeof(pair));
#if PRESTO_PIEZO_GAIN
        int mono = (pair[0] + pair[1]) / 2;
        mono = piezo_presence(mono, &low_accum);
        if (!piezo_decimate(&filter, piezo_loudness(mono), &mono)) continue;
        mono = piezo_master_gain(mono);
        uint32_t duty = piezo_duty(mono, pwm_period);
#else
        uint32_t duty = (uint32_t)(pair[0] + pair[1] + 65536) >> 9;
#endif
        uint32_t cc = presto_sound_muted ? silence : duty << 16;
        memcpy(buffer->buffer->bytes + 4 * written++, &cc, sizeof(cc));
    }
    buffer->sample_count = written;
    if (written) queue_full_audio_buffer(pool, buffer);
    else queue_free_audio_buffer(pool, buffer);
}
