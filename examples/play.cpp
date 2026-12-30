// SPDX-License-Identifier: GPL-2.0-only
// Minimal mono sampler. stdin / stdout are raw little-endian float32 at 48 kHz.
#include "player.h"
#include <cstdio>
#include <vector>

int main(){
    std::vector<float> pcm(fixed::frames);
    fixed::Player player;
    player.init(pcm.data());
    player.requestedStyle=2;
    float dry[240],wet[240];
    while(auto n=std::fread(dry,sizeof(float),240,stdin)){
        player.process(dry,wet,int(n));
        if(std::fwrite(wet,sizeof(float),n,stdout)!=n)return 1;
    }
    std::fprintf(stderr,"%d triggers\n",player.count);
    return std::ferror(stdin)||std::fflush(stdout)!=0;
}
