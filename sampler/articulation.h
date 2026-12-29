// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "bank.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace fixed {
// Prepared before the device starts. Keep only the bright, weakly periodic
// component of the source, never a second full-range voice at the source pitch.
struct Consonant {
#ifdef VOCO_PCM16
    // The host has already calculated the unpitched layer.
    struct {
        const float* ptr;
        int count;
        int size() const { return count; }
        float operator[](int i) const { return ptr[i]; }
    } samples{};
#else
    std::vector<float> samples;
    void prepare(const float* data,const Attack& a){
        const int n=a.length, frame=240;
        const float* x=data+a.offset;
        std::vector<float> high(n);
        // Two real poles suppress the original fundamental. Measure energy
        // before normalization so a quiet vowel never becomes a loud hiss.
        float lp=0,lp2=0,peak=0;
        for(int i=0;i<n;i++){
            lp+=.28f*(x[i]-lp);
            lp2+=.28f*(x[i]-lp-lp2);
            high[i]=x[i]-lp-lp2;
            peak=std::max(peak,std::abs(x[i]));
        }
        samples.clear();
        if(peak<1.e-5f) return;
        const float period=48000.f/a.root;
        const int blocks=(n+frame-1)/frame;
        std::vector<float> energy(blocks),weights(blocks);
        float strongest=0;
        for(int k=0;k<blocks;k++){
            float all=0,hh=0,xy=0,xx=0,yy=0;
            int lo=std::max(0,k*frame-frame), hi=std::min(n,(k+2)*frame);
            for(int i=lo;i<hi;i++){
                all+=x[i]*x[i]; hh+=high[i]*high[i];
                float t=i+period;
                int j=int(t);
                if(j+1>=n) continue;
                float y=high[j]+(t-j)*(high[j+1]-high[j]);
                xx+=high[i]*high[i]; yy+=y*y; xy+=high[i]*y;
            }
            float periodic=std::clamp(xy/std::sqrt(xx*yy+1.e-16f),0.f,1.f);
            float bright=std::sqrt(hh/(all+1.e-12f));
            weights[k]=std::clamp((bright-.06f)*3.f,0.f,1.f)*(1.f-.85f*periodic);
            energy[k]=std::sqrt(hh/(hi-lo));
            strongest=std::max(strongest,energy[k]);
        }
        if(strongest<.012f*peak) return;
        // Find the last significant unvoiced frame before the vowel anchor.
        // A period of sustained hiss is bounded even on a poorly marked cut.
        int last=-1;
        for(int k=0;k<blocks && k*frame<a.anchor;k++)
            if(energy[k]>.18f*strongest && weights[k]>.23f) last=k;
        if(last<0) return;
        int end=std::min({n,a.anchor+720,(last+4)*frame});
        samples.resize(end);
        for(int i=0;i<end;i++){
            int k=i/frame,j=std::min(k+1,blocks-1);
            float alpha=(i%frame)/float(frame);
            float w=weights[k]+alpha*(weights[j]-weights[k]);
            float gain=.083f/std::max(.09f*peak,strongest);
            float fade=std::min(1.f,(end-1-i)/720.f);
            samples[i]=std::clamp(high[i]*gain*w,-.32f,.32f)*fade;
        }
    }
#endif
};

inline int chooseLayer(float hz,int style){
    if(style<2) return 2+4*(hz<138.59f?0:hz<277.18f?1:hz<554.36f?2:3);
    const float key=69.f+12.f*std::log2(hz/440.f);
    return std::clamp(int(std::round((key-firstKey)/keyStep)),0,pitchLayers-1);
}
}
