// SPDX-License-Identifier: GPL-2.0-only
#include "engine.h"
#include "player.h"
#include <new>
#ifdef VOCO_PCM16
#include "voice_bank.h"
#endif

namespace {
// Placement construction also works with firmware that omits C++ startup hooks.
alignas(fixed::Player) unsigned char memory[sizeof(fixed::Player)];
fixed::Player *player;
float *samples;
#ifdef VOCO_PCM16
const a1::Header *image;
const int16_t *pcm16;
#endif
float in[VOCO_BLOCK], wet[VOCO_BLOCK];
uint32_t demoPosition, demoVowels;
bool demo;
constexpr unsigned interval = VOCO_RATE / 2;
constexpr unsigned length = 17 * interval;

void reset() {
    if (player) player->~Player();
    player = new (memory) fixed::Player{};
#ifdef VOCO_PCM16
    player->bind(samples,image->clips,pcm16,image->lengths,a1::stride);
#else
    player->bind(samples, fixed::clips, 16);
#endif
    demoPosition = 0;
}

// Independent of the guitar. Repeat the same 200 Hz triangle 17 times to
// check slot wrap. Never route the probe itself to the DAC.
float probe(unsigned frame) {
    const unsigned t = frame % interval;
    if (t >= 14400) return 0;
    const int x = int(t % 240);
    const float triangle = (60 - std::abs(x - 120)) / 60.f;
    return .32f * triangle * (1.f - t / 14400.f);
}
}

#ifdef VOCO_PCM16
extern "C" int voco_bind_image(float *storage, const void *base, uint32_t bytes) {
    if(!storage || !a1::valid(base,bytes)) return 0;
    static_assert(VOCO_CAPACITY==a1::heads+a1::stride*a1::slots);
    image=static_cast<const a1::Header*>(base);
    pcm16=reinterpret_cast<const int16_t*>(image+1);
    samples=storage;
    for(int i=0;i<a1::heads;i++) samples[i]=pcm16[i]/32768.f;
    std::memcpy(samples+a1::heads,image->detail,sizeof image->detail);
    demo=false;
    reset();
    return image->frames;
}
extern "C" int voco_init(float *storage) {
    return voco_bind_image(storage,reinterpret_cast<const void*>(a1::address),a1::capacity);
}
#else
extern "C" int voco_init(float *storage) {
    if (!storage || fixed::frames < 16 * fixed::Player::headFrames ||
        fixed::frames > VOCO_CAPACITY) return 0;
    for (const auto &layer : fixed::clips) {
        for (const auto &c : layer) {
            if (c.offset < 0 || c.length < 5 || c.offset > fixed::frames - c.length ||
                c.start < 480 || c.end <= c.start || c.end > c.length - 4 ||
                !(c.gain > 0.f) || !std::isfinite(c.gain)) return 0;
        }
    }
    samples = storage;
    for (int i = 0; i < fixed::frames; ++i) samples[i] = fixed::pcm[i] / 32768.f;
    demo = false;
    demoVowels = 0;
    reset();
    return fixed::frames;
}

#endif

extern "C" void voco_process(const int16_t *input, int16_t *output,
                              voco_command command, voco_status *status) {
    if (command == VOCO_CLEAR)
        status->input_peak = status->input_clips = status->output_peak = 0;
    if (command == VOCO_DEMO || command == VOCO_STOP || (demo && demoPosition == length)) {
        demo = command == VOCO_DEMO;
        if (demo) demoVowels = 0;
        reset();
    } else if (command == VOCO_HOME && !demo) {
        player->rewind();
    }

    for (int i = 0; i < VOCO_BLOCK; ++i) {
        const uint32_t peak = std::abs(int(input[i]));
        status->input_peak = std::max(peak, status->input_peak);
        status->input_clips += peak >= 32767;
        in[i] = demo ? probe(demoPosition++) : input[i] / 32768.f;
    }
    player->process(in, wet, VOCO_BLOCK);
    for (int i = 0; i < VOCO_BLOCK; ++i) {
        // Same -12 dB as Seed3. Player limits wet to +/-0.98.
        const float y = wet[i] * .25118864f;
        output[i] = std::isfinite(y) ? int16_t(y * 32768.f) : 0;
        status->output_peak = std::max(status->output_peak, uint32_t(std::abs(int(output[i]))));
    }
    status->picks = player->pickCount;
    status->heads = player->headStarts;
    status->vowels = player->count;
    status->slot = player->count ? (player->count - 1) % 16 + 1 : 0;
    status->hz = uint32_t(player->hz + .5f);
    if (demo) demoVowels = player->count;
    status->demo = demo;
    status->demo_vowels = demoVowels;
}
