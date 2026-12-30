// SPDX-License-Identifier: GPL-2.0-only
// Build the consonants with the same code as the frozen desktop player.
#include "voice_bank.h"
#include "articulation.h"
#include <cstdio>

int main(int argc,char** argv) {
    uint32_t one=1;
    if(argc!=2 || *reinterpret_cast<unsigned char*>(&one)!=1 ||
       fixed::frames<=a1::heads || fixed::frames>int(a1::max_frames)) {
        std::fprintf(stderr,"Need a little-endian host and an 18-zone bank fitting 13 MiB.\n");
        return 1;
    }
    static a1::Header h{};
    h.tag=a1::magic; h.sample_rate=a1::rate; h.frames=fixed::frames;
    std::memcpy(h.clips,fixed::clips,sizeof h.clips);
    for(int i=0;i<a1::slots;i++) {
        auto a=fixed::attacks[i];
        if(a.length<=0 || a.length>a1::stride || a.offset<0 ||
           a.offset>fixed::frames-a.length || a.anchor<0 || a.anchor>a.length ||
           !(a.root>0 && a.root<24000)) return 1;
        std::vector<float> x(a.length);
        for(int j=0;j<a.length;j++) x[j]=fixed::pcm[a.offset+j]/32768.f;
        a.offset=0;
        fixed::Consonant c;
        c.prepare(x.data(),a);
        h.lengths[i]=c.samples.size();
        std::copy(c.samples.begin(),c.samples.end(),h.detail[i]);
    }
    h.crc=a1::checksum(fixed::pcm,h.frames*2,a1::checksum(h.lengths,sizeof h-16));
    FILE* f=std::fopen(argv[1],"wb");
    if(!f) return 1;
    bool ok=std::fwrite(&h,sizeof h,1,f)==1 && std::fwrite(fixed::pcm,2,h.frames,f)==h.frames;
    if(std::fclose(f) || !ok) return 1;
    std::printf("VCA1 / 16 x 18 / %zu bytes / CRC32 %08x\n",sizeof h+2*h.frames,h.crc);
}
