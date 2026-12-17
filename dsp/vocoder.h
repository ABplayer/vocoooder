#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace voc {
constexpr int bands=24, hop=240, rate=48000;
using Spectrum=std::array<float,bands>;

// Unity peak-gain RBJ bandpass filters, logarithmically spaced.
struct Filter {
    float b=0, a1=0, a2=0, z1=0, z2=0;
    void tune(float hz) {
        float w=6.283185307f*hz/rate;
        float alpha=std::sin(w)/(2*4.5f);
        b=alpha/(1+alpha);
        a1=-2*std::cos(w)/(1+alpha);
        a2=(1-alpha)/(1+alpha);
    }
    float step(float x) {
        float y=b*x+z1;
        z1=z2-a1*y;
        z2=-b*x-a2*y;
        return y;
    }
};

struct Filters {
    std::array<Filter,bands> f{};
    Filters(){
        for(int i=0;i<bands;i++) f[i].tune(90*std::pow(8000.f/90,i/float(bands-1)));
    }
    void clear(){ for(auto& b:f) b.z1=b.z2=0; }
};

// The sample waveform alone sets the freeze point. Offline lookahead
// avoids mistaking an internal dip between consonant and vowel for the end.
struct Modulator {
    std::vector<Spectrum> frames;
    int hold=-1;
    Modulator(const float* x,int n) {
        Filters analysis, select;
        std::vector<float> power;
        float peak=0;
        Spectrum env{};
        for(int a=0;a<n;a+=hop) {
            Spectrum energy{};
            float p=0;
            int size=std::min(hop,n-a);
            for(int j=0;j<size;j++){
                float v=x[a+j];
                p+=v*v;
                for(int k=0;k<bands;k++){
                    float y=select.f[k].step(analysis.f[k].step(v));
                    energy[k]+=y*y;
                }
            }
            power.push_back(p/size);
            peak=std::max(peak,power.back());
            for(int k=0;k<bands;k++){
                float value=std::sqrt(energy[k]/size);
                env[k]+=(value-env[k])*(value>env[k]?.8f:.35f);
            }
            frames.push_back(env);
        }
        if(peak<1e-9f) return;
        // Hold the final strong frame (-12 dB relative to the loudest
        // sample block). With a hard cut, hold the very last frame.
        for(int i=0;i<int(power.size());++i)
            if(power[i]>=peak*.0631f) hold=i;
    }
};

// Only the detector sees the transient emphasis. Neither the recorded DI
// nor the carrier has its sustain removed.
struct PickDetector {
    float prev=0, prev2=0, edgePower=0, slowEdge=0, slowLevel=0;
    int cooldown=0, quiet=2;
    void push(float x,float gate){
        float high=x-2*prev+prev2;
        prev2=prev; prev=x;
        // A single click is insufficient evidence for a second pick.
        edgePower+=std::min(high*high,16.f*gate*gate);
    }
    bool update(float rms,float gate){
        // Square-root compression followed by fast/slow envelope contrast.
        float level=std::sqrt(rms);
        float edge=std::sqrt(std::sqrt(edgePower/hop));
        edgePower=0;
        bool attack=level>1.28f*slowLevel ||
                    (edge>1.9f*slowEdge && edge>std::sqrt(gate*.45f));
        bool pick=rms>gate && (quiet>=2 || attack) && !cooldown;
        slowLevel+=.20f*(level-slowLevel);
        slowEdge+=.16f*(edge-slowEdge);
        quiet=rms<.65f*gate ? std::min(quiet+1,2) : 0;
        if(cooldown) --cooldown;
        if(pick) cooldown=9;
        return pick;
    }
};

struct Vocoder {
    PickDetector detector;
    Filters carrier;
    const Modulator* source=nullptr;
    Spectrum gains{};
    std::array<float,hop> delay{};
    int cursor=0, age=0;
    float previousBright=0, inputPower=0, outputPower=0, last=0, transition=0;
    bool frozen=false;
    void stop(){
        source=nullptr;
        frozen=false;
        gains.fill(0);
        carrier.clear();
        last=transition=outputPower=previousBright=0;
    }
    void trigger(const Modulator& mod){
        source=&mod;
        frozen=false;
        age=0;
        // Smooth the change of spectral shapes without replaying a tail.
        transition=last;
        if(mod.hold<0) stop();
    }
    float tick(float x){
        // Align the start of the carrier with the completed detector hop.
        float in=delay[cursor];
        delay[cursor]=x;
        cursor=(cursor+1)%hop;
        if(!source) return 0;
        int frame=age/hop;
        frozen=frame>source->hold;
        const auto& target=source->frames[std::min(frame,source->hold)];
        // Moderate compression and asymmetric saturation add harmonics to
        // a clean DI. Every carrier sample still comes from the guitar.
        inputPower+=(in*in-inputPower)*(in*in>inputPower?.008f:.0005f);
        float v=5.f*in/std::sqrt(.012f+inputPower);
        float bright=v/std::sqrt(1+v*v);
        bright+=.55f*std::abs(bright);
        // Pre-emphasis offsets the natural tilt of plucked strings.
        float delta=bright-previousBright;
        float carrierIn=.22f*bright+7.f*delta/std::sqrt(1+4*delta*delta);
        if(detector.quiet && cursor!=0) carrierIn=0;
        previousBright=bright;
        float sum=0;
        for(int k=0;k<bands;k++){
            gains[k]+=.008f*(target[k]-gains[k]);
            sum+=carrier.f[k].step(carrierIn)*gains[k];
        }
        // Soft output compression. Never synthesize a carrier on silence.
        outputPower+=(sum*sum-outputPower)*(sum*sum>outputPower?.005f:.0004f);
        float y=.32f*sum/std::sqrt(.00036f+outputPower);
        y=y/std::sqrt(1+y*y);
        if(age<96) y=transition+(y-transition)*(age/96.f);
        if(detector.quiet) y*=1.f-float(cursor)/hop;
        ++age;
        last=y;
        return y;
    }
};
} // namespace voc
