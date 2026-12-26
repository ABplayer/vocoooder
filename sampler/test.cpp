// SPDX-License-Identifier: GPL-2.0-only
#include "player.h"
#include <vector>
#include <cassert>
#include <cstdio>
int main(){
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
    assert(fixed::clips[0][0].offset==16*p.headFrames);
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
        assert(p.playing[p.current].data==p.zones[slot].data+240);
        assert(p.playing[p.current].loop_start==p.zones[slot].loop_start-240);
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
    for(int i=0;i<64;i++){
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
    // Exercise all 16 slots in each of the four pitch layers.
    for(int layer=0;layer<4;++layer){
        for(int slot=0;slot<16;++slot){
            p.start(float(98<<layer));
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
    int j=0;
    while(std::fread(x,sizeof(float),240,stdin)==240){
        p.process(x,y,120);p.process(x+120,y+120,120);
        other.process(x,z,67);other.process(x+67,z+67,173);
        for(int i=0;i<240;i++)assert(std::isfinite(y[i]) && std::abs(y[i])<=.98f && std::abs(y[i]-z[i])<.00001f);
        std::fwrite(y,sizeof(float),240,stdout);
        std::fprintf(stderr,"%d,%d,%.3f,%d,%.4f,%d,%d\n",j++,p.count,p.hz,p.layer,p.clarity,p.pick.quiet,p.pending);
    }
    std::fill_n(x,240,0.f);
    for(int i=0;i<12;++i)p.process(x,y,240);
    assert(!p.held);
    for(float v:y)assert(v==0);
    p.rewind();assert(!p.count);
}
