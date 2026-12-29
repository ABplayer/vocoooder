// SPDX-License-Identifier: GPL-2.0-only
#include "stream.h"
#include "player.h"
#include <cassert>
#include <cstdio>
#include <vector>

// Host simulation of the single pending input and two queued output halves.
static void test_dma() {
    home_key key{};
    for(int i=0;i<30;i++) assert(!home_event(&key,1));
    for(int i=0;i<6;i++) assert(!home_event(&key,0));
    for(int i=0;i<5;i++) assert(!home_event(&key,1));
    assert(!home_event(&key,0));
    for(int i=0;i<5;i++) assert(!home_event(&key,1));
    assert(home_event(&key,1));
    for(int i=0;i<60;i++) assert(!home_event(&key,1));
    stream s{};
    int16_t a[VOCO_BLOCK]{}, b[VOCO_BLOCK]{}, c[VOCO_BLOCK]{}, out[VOCO_BLOCK]{};
    a[0] = 1; b[0] = 2; c[0] = 3;
    assert(!receive_input(&s, a, sizeof(a) - 1, 0) && s.stats.bad_size == 1);
    assert(receive_input(&s, a, sizeof(a), 1));
    assert(!receive_input(&s, b, sizeof(b), 2));
    assert(take_input(&s, out) == 2 && out[0] == 2 && s.stats.rx_replaced == 1);
    fill_output(&s, out);
    assert(!out[0] && !s.stats.tx_empty);
    s.stats.ready = 1;
    submit_output(&s, a, 1, 5);
    submit_output(&s, b, 4, 5);
    submit_output(&s, c, 5, 5);
    assert(s.stats.tx_replaced == 1 && s.stats.late == 1 && s.stats.worst_cycles == 5);
    fill_output(&s, out);
    assert(out[0] == 2);
    fill_output(&s, out);
    assert(out[0] == 3);
    fill_output(&s, out);
    assert(!out[0] && s.stats.tx_empty == 1);
}

static void test_demo() {
    int16_t x[VOCO_BLOCK]{}, y[VOCO_BLOCK]{};
    voco_status status{};
    x[0] = -32768;
    voco_process(x, y, VOCO_RUN, &status);
    assert(status.input_peak == 32768 && status.input_clips == 1);
    for (auto v : y) assert(!v);
    x[0] = 0;
    voco_process(x, y, VOCO_CLEAR, &status);
    assert(!status.input_peak && !status.input_clips && !status.output_peak);
    for (int i = 0; i < 17 * VOCO_RATE / 2 / VOCO_BLOCK; ++i) {
        voco_process(x, y, i ? VOCO_RUN : VOCO_DEMO, &status);
        assert(status.demo);
        if (i % 150 == 149) {
            assert(status.vowels == unsigned(i/150 + 1));
            assert(status.slot == unsigned(i/150 % 16 + 1));
        }
    }
    assert(status.demo_vowels == 17 && status.output_peak > 0 && status.output_peak < 8100);
    voco_process(x, y, VOCO_RUN, &status);
    assert(!status.demo && status.demo_vowels == 17 && !status.slot);
    for (auto v : y) assert(!v);
    voco_process(x, y, VOCO_DEMO, &status);
    voco_process(x, y, VOCO_STOP, &status);
    assert(!status.demo && !status.slot);
}

#ifdef VOCO_PCM16
#include "stimulus.h"
#include "voice_bank.h"
#include <fstream>
int main(int argc,char** argv){
    test_dma();
    assert(argc==3 || argc==4);
    std::ifstream f(argv[1],std::ios::binary|std::ios::ate);
    assert(f && f.tellg()>0 && f.tellg()<=a1::capacity);
    uint32_t n=f.tellg();
    std::vector<uint32_t> image((n+3)/4);
    f.seekg(0);
    assert(f.read(reinterpret_cast<char*>(image.data()),n));
    std::vector<float> bank(VOCO_CAPACITY);
    auto init=[&](){return voco_bind_image(bank.data(),image.data(),n);};
    assert(!voco_bind_image(bank.data(),image.data(),n-1));
    image[0]^=1; assert(!init()); image[0]^=1;
    image[n/4-1]^=1; assert(!init()); image[n/4-1]^=1;
    assert(init()>0);
    test_demo();
    assert(init()>0);
    std::ifstream ref(argv[2],std::ios::binary);
    int16_t x[480], y[480], expected[480];
    uint32_t events[2];
    voco_status s{};
    int blocks=0;
    while(source_block(x,blocks,argc==4)) {
        for(int j=0;j<480;j+=VOCO_BLOCK) voco_process(x+j,y+j,VOCO_RUN,&s);
        assert(ref.read(reinterpret_cast<char*>(expected),sizeof expected));
        assert(ref.read(reinterpret_cast<char*>(events),sizeof events));
        assert(!std::memcmp(y,expected,sizeof y));
        assert(events[0]==s.picks && events[1]==s.vowels);
        ++blocks;
    }
    assert(!std::ferror(stdin) && blocks && ref.peek()==EOF);
    if(argc==3) assert(s.vowels==20);
    std::printf("A1 DMA, bank, demo 17->1, desktop PCM16 + events identical: %d frames, %u vowels\n",
                blocks*480,s.vowels);
}
#else
int main(int argc, char **) {
    test_dma();
    std::vector<float> bank(VOCO_CAPACITY);
    assert(!voco_init(nullptr));
    assert(voco_init(bank.data()) == fixed::frames);
    test_demo();
    assert(voco_init(bank.data()) == fixed::frames); // New boot, align analysis phases.

    // Feed mono signed PCM16 on stdin. Compare against the original player
    // with Seed3 block boundaries, before any sound-card or analogue gain.
    fixed::Player reference;
    reference.bind(bank.data(), fixed::clips, 16);
    voco_status status{};
    int16_t x[480]{}, y[480]{};
    float in[480], wet[480];
    uint32_t frames = 0;
    // Default self-test requires no private recordings. With an argument read stdin.
    for (;;) {
        size_t n = 480;
        if (argc > 1) {
            n = std::fread(x, sizeof(int16_t), 480, stdin);
            if (!n) break;
        } else {
            if (frames == 8 * VOCO_RATE) break;
            for (int i = 0; i < 480; ++i) {
                const int t = (frames + i) % (VOCO_RATE / 2);
                x[i] = t < 16800 ? int16_t(14000 * std::sin(t * 6.28318530718 * 220 / VOCO_RATE)) : 0;
            }
        }
        std::fill(x+n, x+480, 0);
        for (int i = 0; i < 480; ++i) in[i] = x[i]/32768.f;
        for (int i = 0; i < 480; i+=120) reference.process(in+i, wet+i, 120);
        for (int i = 0; i < 480; i+=VOCO_BLOCK) voco_process(x+i, y+i, VOCO_RUN, &status);
        for (int i = 0; i < 480; ++i) assert(y[i] == int16_t(wet[i] * .25118864f * 32768.f));
        assert(status.vowels == uint32_t(reference.count));
        assert(status.picks == uint32_t(reference.pickCount));
        frames += n;
    }
    assert(!std::ferror(stdin) && frames > 0);
    if (argc == 1) assert(status.vowels == 16);
    std::printf("DMA, wet-only, demo 17 -> 1 OK. Reference: %u frames, %u vowels\n",
                frames, status.vowels);
}
#endif
