// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <array>

namespace voc {
// Estimate fixed mains lines over whole 100 ms windows (5 and 6 cycles).
// Learn during rests. No microphone calibration or changes to the dry path.
struct Mains {
    struct Line {
        float c,s,co=1,si=0,xc=0,xs=0,a=0,b=0;
        explicit Line(float hz):c(std::cos(6.283185307f*hz/48000)),s(std::sin(6.283185307f*hz/48000)){}
        float tick(float x){
            xc+=co*x; xs+=si*x;
            float hum=co*a+si*b, next=co*c-si*s;
            si=si*c+co*s; co=next;
            return hum;
        }
        float power() const {return (xc*xc+xs*xs)/2400.f;}
        void finish(bool learn,bool present){
            if(learn){
                a=present?xc/2400.f:0;
                b=present?xs/2400.f:0;
            }
            xc=xs=si=0; co=1;
        }
    };
    Line left{50},right{60};
    // Check a 1 ms lag sinusoidal recurrence. This lets a new weak
    // mains tone be identified before the first full learning window.
    std::array<float,96> history{};
    int index=0, filled=0;
    float error=0, center=0, raw=0, delta=0, prev=0;
    int lineHops=0;
    bool humOnly(){
        // The recurrence alone also passes tones near multiples of 1 kHz.
        bool line=center>1e-10f && error<.008f*center && delta<.009f*raw;
        lineHops=line?std::min(lineHops+1,8):0;
        delta=0;
        error=center=raw=0;
        return line;
    }
    float energy=0, estimate=0;
    int samples=0;
    bool rest=true;
    float tick(float x,bool quiet){
        if(filled) delta+=(x-prev)*(x-prev);
        prev=x;
        if(filled>=96){
            float mid=history[(index+48)%96];
            float diff=x+history[index]-1.88f*mid;
            center+=mid*mid;
            error+=diff*diff;
        } else ++filled;
        history[index]=x; index=(index+1)%96;
        raw+=x*x;
        rest&=quiet;
        energy+=x*x;
        float residual=x-left.tick(x)-right.tick(x);
        if(++samples==4800){
            bool hum=left.power()+right.power()>.85f*energy && energy>.001f;
            bool learn=rest || energy<.01f*estimate;
            if(learn) estimate=hum?energy:0;
            left.finish(learn,hum); right.finish(learn,hum);
            samples=0; energy=0; rest=true;
        }
        return residual;
    }
};

// Sidechain only. Bounded gain is implemented by scaling the threshold.
// User setting remains the reference for strong signals.
struct Sensitivity {
    float floor=.00015f, peak=0, threshold=.01259f;
    void update(float rms,float knob,bool rest,bool started){
        if(rest && rms<threshold){
            floor+=(rms-floor)*(rms>floor?.025f:.12f);
        }
        peak=std::max(peak*.996f,rms);
        threshold=std::max(6.f*floor,knob*std::clamp(peak*7.f,started?.14f:.57f,1.f));
    }
};
}
