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
    // Preserve high-frequency articulation without copying the sample's
    // fundamental or looping the consonant during the held vowel.
    std::vector<float> articulation;
    Modulator(const float* x,int n) {
        Filters analysis, select;
        float low=0, low2=0;
        for(int j=0;j<std::min(n,rate/6);j++){
            low+=.18f*(x[j]-low);
            float hi=x[j]-low;
            low2+=.18f*(hi-low2);
            articulation.push_back((hi-low2)*std::min(1.f,(rate/6-j)/2400.f));
        }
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
    float prev=0, prev2=0, edgePower=0;
    float slopePower=0;
    float prevHigh=0, prevHigh2=0, burst=0, burstPeak=0;
    // Complementary low, low-mid, presence and treble bands at 48 kHz.
    float lp150=0, lp500=0, lp2k=0;
    std::array<float,4> power{}, baseline{};
    int refractory=0, sharp=0;
    struct Energy { float level, slope, edge; };
    std::array<Energy,9> window{};
    int head=0;
    int cooldown=0, quiet=2;
    void push(float x,float gate){
        float high=x-2*prev+prev2;
        float detail=high-2*prevHigh+prevHigh2;
        prevHigh2=prevHigh; prevHigh=high;
        if(std::abs(detail)>gate) ++sharp;
        burst+=std::min(detail*detail,64.f*gate*gate);
        lp150+=.01944f*(x-lp150);
        lp500+=.06335f*(x-lp500);
        lp2k+=.23033f*(x-lp2k);
        float band[]={lp150,lp500-lp150,lp2k-lp500,x-lp2k};
        for(int i=0;i<4;i++) power[i]+=band[i]*band[i];
        slopePower+=(x-prev)*(x-prev);
        prev2=prev; prev=x;
        edgePower+=std::min(high*high,16.f*gate*gate);
    }
    bool update(float rms,float gate){
        // Compare a 15 ms attack with the preceding 30 ms. Shorter
        // windows can repeatedly fire on half cycles of low guitar notes.
        window[head]={rms*rms,slopePower/hop,edgePower/hop};
        head=(head+1)%window.size();
        slopePower=edgePower=0;
        Energy recent{}, base{};
        for(int i=0;i<9;i++){
            const auto& w=window[(head+i)%9];
            auto& out=i<6 ? base : recent;
            out.level+=w.level; out.slope+=w.slope; out.edge+=w.edge;
        }
        bool attack=recent.level>1.4f*base.level ||
                    recent.slope>1.85f*base.slope ||
                    (recent.edge>5.f*base.edge && recent.edge>gate*gate*.25f);
        // A weak isolated 50/60 Hz sinusoid is not a pick. Use slope
        // and high-band evidence during startup before the hum model locks.
        bool lowOnly=recent.slope<.000095f*recent.level && rms<.023f;
        int rises=0;
        for(int i=0;i<4;i++){
            float level=power[i]/hop;
            if(level>3.f*baseline[i] && level>gate*gate*.025f) ++rises;
            baseline[i]+=.14f*(level-baseline[i]);
            power[i]=0;
        }
        // Strong high-band pick noise can override the slower energy lock.
        // Clip individual spikes and compare against the previous burst.
        float detail=burst/hop;
        bool crisp=sharp>=10 && detail>4.f*burstPeak && detail>gate*gate*2.f;
        bool fast=crisp || (rises>=3 && recent.edge>8.f*base.edge && recent.edge>gate*gate*.25f);
        burstPeak=std::max(detail,.60f*burstPeak);
        // A clipped-off overlapping note can have a large derivative but
        // falling energy. Do not advance on that isolated discontinuity.
        if(sharp<10 && recent.level<.39f*base.level) fast=attack=false;
        burst=0; sharp=0;
        bool pick=!lowOnly && rms>gate &&
                  (quiet>=2 || (attack && !cooldown) || (fast && !refractory));
        quiet=(rms<gate*.40f || (lowOnly && quiet>=2)) ? std::min(quiet+1,2) : 0;
        if(cooldown) --cooldown;
        if(refractory) --refractory;
        if(pick){
            cooldown=(rms<.015f && !crisp)?19:15;
            refractory=9;
        }
        return pick;
    }
};

struct Vocoder {
    PickDetector detector;
    Filters carrier;
    const Modulator* source=nullptr;
    Spectrum gains{}, bandPower{};
    std::array<float,hop> delay{};
    int cursor=0, age=0;
    float previousBright=0, inputPower=0, outputPower=0, last=0, transition=0;
    bool frozen=false;
    void stop(){
        source=nullptr;
        frozen=false;
        gains.fill(0);
        bandPower.fill(0);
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
            // Partially flatten the carrier so bass-heavy DIs leave room
            // for the formants. A noise floor bounds gain in empty bands.
            float band=carrier.f[k].step(carrierIn);
            float& p=bandPower[k];
            p+=(band*band-p)*.002f;
            float clarity=(.065f+.004f*k)/std::sqrt(.003f+p);
            sum+=band*gains[k]*clarity;
        }
        // Soft output compression. Never synthesize a carrier on silence.
        outputPower+=(sum*sum-outputPower)*(sum*sum>outputPower?.005f:.0004f);
        float y=.32f*sum/std::sqrt(.00036f+outputPower);
        if(age<int(source->articulation.size()) && !frozen && !detector.quiet)
            y+=1.5f*source->articulation[age];
        y=y/std::sqrt(1+y*y);
        if(age<96) y=transition+(y-transition)*(age/96.f);
        if(detector.quiet) y*=1.f-float(cursor)/hop;
        ++age;
        last=y;
        return y;
    }
};
} // namespace voc
