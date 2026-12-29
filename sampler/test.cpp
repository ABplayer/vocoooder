// SPDX-License-Identifier: GPL-2.0-only
#include "player.h"
#include <vector>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#ifdef VOCO_SAMPLER
// beta2.8.1 desktop reference. Run the same picker and sampler on 120-frame
// and 160-frame buffers, before board gain, PCM16 output and codec latency.
static void checkClarity(float* samples){
    static_assert(fixed::pitchLayers==18 && fixed::firstKey==37 && fixed::keyStep==3);
    fixed::Player desktop, nanoBlocks;
    desktop.bind(samples,fixed::clips,16,fixed::attacks);
    nanoBlocks.bind(samples,fixed::clips,16,fixed::attacks);
    desktop.automatic=nanoBlocks.automatic=false;
    assert(desktop.requestedStyle==2 && nanoBlocks.requestedStyle==2);
    constexpr int periods[]={600,320,192,96,48,240};
    constexpr int keys[]={40,52,58,70,82,55};
    // Isolated triangle pulses, 320 ms on and 180 ms off. The 17th pick
    // must return to slot 1. Only the 80 Hz case needs an extra pitch hop.
    for(int i=0;i<17;i++){
        int period=periods[i%6];
        float peak=0;
        for(int block=0;block<50;block++){
            float x[480],a[480],b[480];
            for(int j=0;j<480;j++){
                const int t=(block*480+j)%period;
                x[j]=block<32?.28f*(1.f-4.f*std::abs(t-period/2)/period):0.f;
            }
            for(int j=0;j<480;j+=120)desktop.process(x+j,a+j,120);
            for(int j=0;j<480;j+=160)nanoBlocks.process(x+j,b+j,160);
            for(int j=0;j<480;j++){
                assert(std::isfinite(a[j]) && a[j]==b[j]);
                peak=std::max(peak,std::abs(a[j]));
            }
            int expected=i+(block>=(i%6==0?2:1));
            for(auto p:{&desktop,&nanoBlocks}){
                assert(p->count==expected);
                if(block==3){
                    assert(p->held && p->headSlot==i%16 && p->style==2);
                    assert(p->headDelay==5 && p->vowelDelay==(i%6==0?20:15));
                    assert(fixed::rootKey(p->layer)==keys[i%6]);
                }
                if(block==49)assert(!p->held && a[479]==0);
            }
        }
        assert(peak>0);
    }
}
#endif

int main(int argc,char** argv){
    (void)argc; (void)argv;
    std::vector<float> samples(fixed::frames);
    fixed::Player p, other;
    p.init(samples.data()); other.init(samples.data());
    float x[240]{},y[240],z[240];
    for(int j=0;j<400;j++){
        p.process(x,y,240);
        for(float v:y)assert(v==0);
    }
    assert(!p.count && p.headStarts==0);
    // Verify the onset strip, vowel entry and early release of each slot.
    int dataStart=16*p.headFrames;
#ifdef VOCO_SAMPLER
    for(const auto& a:fixed::attacks){
        assert(a.offset==dataStart && a.length>0 && a.length<=5760);
        assert(a.anchor>0 && a.anchor<=a.length);
        dataStart+=a.length;
    }
#endif
    assert(fixed::clips[0][0].offset==dataStart);
    for(int slot=0;slot<16;++slot){
        p.count=slot;
        p.pending=2;
        p.beginHead();
        assert(p.headDelay==5 && p.headSlot==slot);
        p.pick.quiet=0;
        p.process(x,y,240);
        float level=0;
        for(float v:y)level+=v*v;
        assert(level>1e-4f);
        assert(p.headPos==240 && p.count==slot);
        p.start(98);
        assert(p.playing[p.current].data==p.zones[p.layer*16+slot].data+240);
        assert(p.playing[p.current].loop_start==p.zones[p.layer*16+slot].loop_start-240);
        assert(p.count==slot+1);
        p.rewind();
        for(int j=0;j<10;++j)p.process(x,y,240);
        assert(!p.held && p.count==0 && p.headPos==p.headFrames);
        for(float v:y)assert(v==0);
    }
    p=fixed::Player{};
    p.init(samples.data());
    p.hz=165; p.notePeak=.1f;
    assert(p.follow(660,.005f)==165);
    assert(p.follow(82.5f,.005f)==165);
    assert(p.follow(330,.09f)==330);
    assert(p.follow(181,.009f)==181);
    p.release();
    for(int i=0;i<16*fixed::pitchLayers;i++){
        auto& zone=p.zones[i];
        assert(zone.data>=samples.data() && zone.data+zone.frames<=samples.data()+samples.size());
        const int start=zone.loop_start, end=zone.loop_end;
        assert(start>0 && end>start+480 && end+4<=int(zone.frames));
        assert(zone.data[start-1]==zone.data[end-1]);
        for(int j=0;j<4;++j) assert(zone.data[start+j]==zone.data[end+j]);
        const double root=440*std::exp2((zone.root_key-69)/12.);
        const double cycles=(end-start)*root/48000;
        assert(std::abs(cycles-std::round(cycles))<=root/96000+.00001);
    }
    // Exercise all 16 slots in every pitch layer.
    for(int layer=0;layer<fixed::pitchLayers;++layer){
        for(int slot=0;slot<16;++slot){
            p.start(440.f*std::exp2((fixed::rootKey(layer)-69)/12.f));
            assert(p.count==slot+1 && p.layer==layer);
            auto& v=p.voice[p.current];
            float minPower=1, maxPower=0;
            // Five seconds spans many wraps, even for the longest vowel.
            for(int block=0;block<1000;++block){
                std::fill_n(y,240,0.f);std::fill_n(z,240,0.f);
                v.Process(y,z,0,240);
                float power=0;
                for(float s:y){assert(std::isfinite(s)); power+=s*s/240;}
                if(block>=90){
                    minPower=std::min(minPower,power);
                    maxPower=std::max(maxPower,power);
                }
                assert(v.Active());
            }
            assert(minPower>1e-6f && maxPower<.20f);
            p.release();
            for(int block=0;block<8;++block)v.Process(y,z,0,240);
            assert(!v.Active());
        }
        p.rewind();
    }
#ifdef VOCO_SAMPLER
    checkClarity(samples.data());
    // Replay the same DI with each style and the same initial slot. Begin
    // with fresh detector/voice state after the loop and release checks.
    p=fixed::Player{};
    p.init(samples.data());
    const int style=argc>1?std::atoi(argv[1]):2;
    const int slot=argc>2?std::atoi(argv[2]):1;
    if(style<0 || style>2 || slot<1 || slot>16) return 2;
    p.requestedStyle=other.requestedStyle=style;
    p.count=other.count=slot-1;
    p.automatic=other.automatic=false;
#endif
    int j=0;
    while(std::fread(x,sizeof(float),240,stdin)==240){
#ifdef VOCO_SAMPLER
        int before=p.count;
#endif
        p.process(x,y,120);p.process(x+120,y+120,120);
        other.process(x,z,67);other.process(x+67,z+67,173);
        for(int i=0;i<240;i++)assert(std::isfinite(y[i]) && std::abs(y[i])<=.98f && std::abs(y[i]-z[i])<.00001f);
        std::fwrite(y,sizeof(float),240,stdout);
#ifdef VOCO_SAMPLER
        ++j;
        if(p.count!=before){
            assert(p.style==style && p.held && p.hz>0);
            std::fprintf(stderr,"%d,%d,%.5f,%d,%d,%d,%d\n",j,before%16+1,p.hz,
                         fixed::rootKey(p.layer),p.headDelay,p.vowelDelay,p.detailEnd/48);
        }
#else
        std::fprintf(stderr,"%d,%d,%.3f,%d,%.4f,%d,%d\n",j++,p.count,p.hz,p.layer,p.clarity,p.pick.quiet,p.pending);
#endif
    }
    std::fill_n(x,240,0.f);
    for(int i=0;i<12;++i)p.process(x,y,240);
    assert(!p.held);
    for(float v:y)assert(v==0);
    p.rewind();assert(!p.count);
}
