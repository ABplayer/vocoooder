// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cmath>
#include <cstdio>
#include <cstdint>

// Eight seconds including low E, retriggers, slides and abrupt stops.
inline bool source_block(int16_t *x,int block,bool from_stdin) {
    if(from_stdin) {
        auto n=std::fread(x,sizeof(int16_t),480,stdin);
        if(!n) return false;
        for(;n<480;n++) x[n]=0;
    } else {
        if(block>=800) return false;
        for(int j=0;j<480;j++) {
            int t=(block%40)*480+j;
            double f=82.4*std::pow(2.,(block/40%10)*.41);
            x[j]=t<13600 ? int16_t(12000*std::sin(t*(f+t*.0004)*6.28318530718/48000)) : 0;
        }
    }
    return true;
}
