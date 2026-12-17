#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// Prepared once per sample, outside the audio callback. Used only when
// the original clip or its PSOLA output would end before the guitar note.
struct SustainTable {
    static constexpr int size=256;
    std::array<float,size+1> cycle{};
    int end=0;
    float floorPower=0;

    SustainTable(const float* x,int n) {
        // Locate the audible tail. Ignore DC and trailing zero padding.
        auto power=[&](int i,int stop){
            double sum=0, sq=0;
            for(int j=i;j<stop;j++){sum+=x[j]; sq+=x[j]*x[j];}
            int count=stop-i;
            return float((sq-sum*sum/count)/count);
        };
        constexpr int frame=240;
        float peak=0;
        for(int i=0;i+frame<=n;i+=frame) peak=std::max(peak,power(i,i+frame));
        if(peak<1e-8f) return;
        for(int i=n;i>=frame;i-=frame){
            if(power(i-frame,i)>peak*.01f){end=i;break;}
        }
        if(!end) return;
        floorPower=peak*.001f;

        // Estimate the colour of a local voiced section, even when the
        // entire clip has no well-defined root. Prefer the shortest good lag.
        constexpr int span=480;
        float best=0;
        int center=0, period=0;
        for(int pass=0;pass<8;pass++){
            int a=std::max(0,(end-span)* (pass+1)/9);
            if(a+span>n || power(a,a+span)<peak*.04f) continue;
            for(int lag=48;lag<=480 && a+span+lag<=end;lag+=2){
                float ab=0,aa=0,bb=0;
                for(int j=a;j<a+span;j+=4){
                    ab+=x[j]*x[j+lag]; aa+=x[j]*x[j]; bb+=x[j+lag]*x[j+lag];
                }
                float score=ab/std::sqrt(aa*bb+1e-15f)-.00035f*lag;
                if(score>best){
                    best=score;
                    period=lag;
                    center=a+(span+lag)/2;
                }
            }
        }
        // Windowed Fourier coefficients produce a seamless cycle. For an
        // entirely aperiodic sample, use a soft pitched tail, never dry audio.
        constexpr float tau=6.28318530718f;
        float norm=0, high=0;
        for(int k=1;k<=12;k++){
            float s=0,c=0;
            if(best>.40f){
                for(int j=-period;j<period;j++){
                    float phase=tau*j/period;
                    float w=.5f+.5f*std::cos(phase*.5f);
                    float v=x[center+j]*w;
                    s+=v*std::sin(k*phase);
                    c+=v*std::cos(k*phase);
                }
                s*=2.f/period; c*=2.f/period;
            }
            if(k==1 && std::hypot(s,c)<.25f*std::sqrt(peak)){
                s=.25f*std::sqrt(peak); c=0;
            }
            for(int j=0;j<size;j++){
                float phase=tau*k*j/size;
                cycle[j]+=s*std::sin(phase)+c*std::cos(phase);
            }
        }
        for(int j=0;j<size;j++){
            norm+=cycle[j]*cycle[j];
            high=std::max(high,std::abs(cycle[j]));
        }
        float scale=std::min(.8f/std::max(high,1e-8f),.55f*std::sqrt(peak*size/std::max(norm,1e-12f)));
        for(auto& v:cycle) v*=scale;
        cycle[size]=cycle[0];
    }

    float sample(float phase) const {
        int i=int(phase);
        return cycle[i]+(cycle[i+1]-cycle[i])*(phase-i);
    }
};
