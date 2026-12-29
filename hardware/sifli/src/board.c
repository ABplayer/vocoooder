// SPDX-License-Identifier: GPL-2.0-only
// R16N16 HCPU only. API references and tested SDK revision in ../README.md.
#include <rtthread.h>
#include <rtdevice.h>
#include <bf0_hal.h>
#include <bf0_hal_hlp.h>
#include <drivers/audio.h>
#include <drv_audprc.h>
#include <mem_section.h>
#include "stream.h"

#ifndef BSP_USING_BOARD_SF32LB52_NANO_N16R16
#error "Use sf32lb52-nano_n16r16_hcpu"
#endif
#if !defined(BSP_USING_PSRAM) || !defined(BSP_AUDPRC_RX0_DMA) || !defined(BSP_AUDPRC_TX0_DMA)
#error "PSRAM and full duplex audio DMA required"
#endif
_Static_assert(CFG_AUDIO_RECORD_PIPE_SIZE == VOCO_BLOCK * sizeof(int16_t), "Unexpected SDK DMA half");
#define STR1(x) #x
#define STR(x) STR1(x)

#ifdef VOCO_PCM16
#define PROFILE "A1 clarity18"
#else
#define PROFILE "A0 original4"
#endif

static float bank_storage[VOCO_CAPACITY] L2_RET_BSS_SECT(voco_bank);
static struct stream audio;
static struct voco_status snapshot;
static volatile enum voco_command request;
static struct rt_semaphore input_ready;
static rt_device_t codec, prc;
static uint32_t budget;
static int16_t input[VOCO_BLOCK], output[VOCO_BLOCK];

static void on_rx(uint8_t channel, uint8_t *data, rt_size_t bytes) {
    if (channel == 0 && receive_input(&audio, data, bytes, DWT->CYCCNT))
        rt_sem_release(&input_ready);
}

// The pinned SDK passes the just-completed TX DMA half to tx_complete.
// Write exactly that half, even on starvation. Never replay stale audio.
static rt_err_t on_tx(rt_device_t dev, void *half) {
    (void)dev;
    if (!half) return -RT_EINVAL;
    fill_output(&audio, half);
    return RT_EOK;
}

static int configure(rt_device_t device, int type, int sub, int route) {
    struct rt_audio_caps c = {0};
    c.main_type = type;
    c.sub_type = sub;
    if (type == AUDIO_TYPE_SELECTOR || type == AUDIO_TYPE_MIXER) {
        c.udata.value = route;
    } else {
        c.udata.config.channels = 1;
        c.udata.config.samplerate = VOCO_RATE;
        c.udata.config.samplefmt = 16;
    }
    return rt_device_control(device, AUDIO_CTL_CONFIGURE, &c);
}

#define CHECK(call) do { int rc = (call); if (rc != RT_EOK) { \
    rt_kprintf("voco init failure line=%d rc=%d\n", __LINE__, rc); return -1; } } while (0)

static int start_audio(void) {
    int codec_stream = AUDIO_STREAM_RXandTX |
        ((1 << HAL_AUDCODEC_ADC_CH0) | (1 << HAL_AUDCODEC_DAC_CH0)) << 8;
    int prc_stream = AUDIO_STREAM_RXandTX |
        ((1 << HAL_AUDPRC_RX_CH0) | (1 << HAL_AUDPRC_TX_CH0)) << 8;
    struct rt_audio_sr_convert rate = {0};
    rate.channel = 1;
    rate.source_sr = rate.dest_sr = VOCO_RATE;

    CHECK(rt_sem_init(&input_ready, "voco_rx", 0, RT_IPC_FLAG_FIFO));
    prc = rt_device_find("audprc");
    codec = rt_device_find("audcodec");
    if (!prc || !codec) return -1;
    CHECK(rt_device_open(prc, RT_DEVICE_OFLAG_RDWR));
    CHECK(rt_device_open(codec, RT_DEVICE_OFLAG_WRONLY));
    CHECK(rt_device_control(codec, AUDIO_CTL_SETINPUT, (void *)AUDPRC_RX_FROM_CODEC));
    CHECK(configure(codec, AUDIO_TYPE_INPUT, 1 << HAL_AUDCODEC_ADC_CH0, 0));
    CHECK(rt_device_control(prc, AUDIO_CTL_SETINPUT, (void *)AUDPRC_RX_FROM_CODEC));
    CHECK(configure(prc, AUDIO_TYPE_INPUT, 0, 0));
    CHECK(rt_device_control(codec, AUDIO_CTL_SETOUTPUT, (void *)AUDPRC_TX_TO_CODEC));
    CHECK(configure(codec, AUDIO_TYPE_OUTPUT, 1 << HAL_AUDCODEC_DAC_CH0, 0));
    CHECK(rt_device_control(prc, AUDIO_CTL_SETOUTPUT, (void *)AUDPRC_TX_TO_CODEC));
    CHECK(rt_device_control(prc, AUDIO_CTL_OUTPUTSRC, &rate));
    // Both sides select only TX0. No microphone sidetone or dry path.
    CHECK(configure(prc, AUDIO_TYPE_SELECTOR, 0xff, 0x5050));
    CHECK(configure(prc, AUDIO_TYPE_MIXER, 0xff, 0x5050));
    CHECK(configure(prc, AUDIO_TYPE_OUTPUT, HAL_AUDPRC_TX_CH0, 0));
    CHECK(rt_device_control(codec, AUDIO_CTL_MUTE, (void *)1));
    rt_device_set_audprc_dma_rx_callback(on_rx);
    CHECK(rt_device_set_tx_complete(prc, on_tx));
    CHECK(rt_device_control(codec, AUDIO_CTL_START, &codec_stream));
    CHECK(rt_device_control(prc, AUDIO_CTL_START, &prc_stream));
    return 0;
}

static int voco(int argc, char **argv) {
    enum voco_command cmd = VOCO_RUN;
    if (argc == 2 && !strcmp(argv[1], "demo")) cmd = VOCO_DEMO;
    else if (argc == 2 && !strcmp(argv[1], "home")) cmd = VOCO_HOME;
    else if (argc == 2 && !strcmp(argv[1], "stop")) cmd = VOCO_STOP;
    else if (argc == 2 && !strcmp(argv[1], "clear")) cmd = VOCO_CLEAR;
    else if (argc != 1) {
        rt_kprintf("voco [demo|stop|home|clear]\n");
        return -1;
    }

    rt_base_t irq = rt_hw_interrupt_disable();
    struct stream_stats s = audio.stats;
    struct voco_status p = snapshot;
    if (s.ready && cmd != VOCO_RUN) request = cmd;
    rt_hw_interrupt_enable(irq);
    if (!s.ready) rt_kprintf("voco not ready\n");
    rt_kprintf("profile=" PROFILE " ready=%u\n",s.ready);
    rt_kprintf("rx=%u tx=%u rendered=%u bad=%u rx_drop=%u tx_empty=%u tx_drop=%u\n",
               s.rx, s.tx, s.rendered, s.bad_size, s.rx_replaced, s.tx_empty, s.tx_replaced);
    rt_kprintf("max_cycles=%u budget=%u late=%u in_peak=%u in_clip=%u out_peak=%u\n",
               s.worst_cycles, budget, s.late, p.input_peak, p.input_clips, p.output_peak);
    rt_kprintf("picks=%u heads=%u vowels=%u slot=%u hz=%u demo=%u demo_vowels=%u\n",
               p.picks, p.heads, p.vowels, p.slot, p.hz, p.demo, p.demo_vowels);
    return 0;
}
MSH_CMD_EXPORT(voco, Vocoooder status or demo stop home);

static int run(void) {
    int frames = voco_init(bank_storage);
    if (!frames) {
        rt_kprintf("voco " PROFILE " invalid bank, audio disabled.\n");
        return -1;
    }
    uint32_t clock = HAL_RCC_GetHCLKFreq(CORE_ID_HCPU);
    if (!HAL_DBG_DWT_IsInit()) HAL_DBG_DWT_Init();
    budget = clock / (VOCO_RATE / VOCO_BLOCK);
    rt_kprintf("voco " STR(VOCO_BUILD) " R16N16 " PROFILE " bank=%d clock=%u 48000Hz mono 160 frames\n",
               frames, clock);
    if (start_audio()) return -1;
    struct voco_status state = {0};
    struct home_key key = {0};
    unsigned flash = 0, previous = 0, last_tx = 0, stalled = 0;
    while (1) {
        if (rt_sem_take(&input_ready, rt_tick_from_millisecond(250)) != RT_EOK)
            return -1;
        rt_base_t irq = rt_hw_interrupt_disable();
        uint32_t stamp = take_input(&audio, input);
        enum voco_command cmd = request;
        request = VOCO_RUN;
        rt_hw_interrupt_enable(irq);

        if (cmd == VOCO_CLEAR) {
            irq = rt_hw_interrupt_disable();
            audio.stats.worst_cycles = audio.stats.late = 0;
            rt_hw_interrupt_enable(irq);
        }
        if (home_event(&key, rt_pin_read(BSP_KEY2_PIN) == PIN_HIGH) &&
            cmd == VOCO_RUN && !state.demo) cmd = VOCO_HOME;

        // Discard the analogue power-up transient before advancing the sequence.
        if (audio.stats.ready) voco_process(input, output, cmd, &state);
        else memset(output, 0, sizeof(output));
        if (state.vowels > previous) flash = VOCO_RATE / VOCO_BLOCK / 25 + 1;
        previous = state.vowels;
        if (flash) rt_pin_write(31, --flash ? PIN_LOW : PIN_HIGH);

        irq = rt_hw_interrupt_disable();
        snapshot = state;
        submit_output(&audio, output, DWT->CYCCNT - stamp, budget);
        const unsigned tx = audio.stats.tx;
        rt_hw_interrupt_enable(irq);
        stalled = last_tx == tx ? stalled + 1 : 0;
        if (stalled >= 75) return -1;
        last_tx = tx;
        if (!audio.stats.ready && tx >= 30 && audio.stats.rendered >= 30) {
            CHECK(rt_device_control(codec, AUDIO_CTL_MUTE, RT_NULL));
            audio.stats.ready = 1;
            rt_pin_write(32, PIN_LOW);
        }
    }
}

int main(void) {
    HAL_PIN_Set(PAD_PA31, GPIO_A31, PIN_NOPULL, 1);
    HAL_PIN_Set(PAD_PA32, GPIO_A32, PIN_NOPULL, 1);
    HAL_PIN_Set(PAD_PA33, GPIO_A33, PIN_PULLDOWN, 1);
    rt_pin_mode(BSP_KEY2_PIN, PIN_MODE_INPUT_PULLDOWN);
    rt_pin_mode(31, PIN_MODE_OUTPUT);
    rt_pin_mode(32, PIN_MODE_OUTPUT);
    rt_pin_write(31, PIN_HIGH);
    rt_pin_write(32, PIN_HIGH);
    run();
    audio.stats.ready = 0;
    if (codec && codec->ref_count) rt_device_control(codec, AUDIO_CTL_MUTE, (void *)1);
    rt_pin_write(32, PIN_HIGH);
    rt_kprintf("voco stopped: check DMA, codec and bank. Reset after fixing.\n");
    for (;;) {
        rt_pin_write(31, PIN_LOW);
        rt_thread_mdelay(250);
        rt_pin_write(31, PIN_HIGH);
        rt_thread_mdelay(250);
    }
}
