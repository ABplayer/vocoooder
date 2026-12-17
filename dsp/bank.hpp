#pragma once
#include <cstdint>
#include <cstddef>

// VCB1 little endian, mono PCM16 at 48 kHz. Views borrow the verified buffer.
namespace vcb {
constexpr size_t limit = 1792 * 1024;
struct Slice {
    const uint8_t* pcm;
    uint32_t frames, root;
    int sample(size_t i) const {
        int v = pcm[i*2] | (pcm[i*2+1]<<8);
        return v<32768 ? v : v-65536;
    }
};
struct Bank { uint32_t count; Slice slices[64]; };
inline uint32_t word(const uint8_t* p) {
    return p[0] | (p[1]<<8) | (p[2]<<16) | (uint32_t(p[3])<<24);
}
inline bool parse(const uint8_t* p, size_t n, Bank& out) {
    if(!p || n<12 || n>limit || word(p)!=0x31424356) return false;
    n-=4;
    uint32_t crc=0xffffffff;
    for(size_t i=0;i<n;i++){
        crc^=p[i];
        for(int j=0;j<8;j++) crc=(crc>>1)^((crc&1)?0xedb88320u:0);
    }
    if(~crc!=word(p+n)) return false;
    Bank b{};
    b.count=word(p+4);
    if(!b.count || b.count>64) return false;
    size_t pos=8;
    for(unsigned i=0;i<b.count;i++){
        if(n-pos<8) return false;
        uint32_t frames=word(p+pos), root=word(p+pos+4);
        pos+=8;
        if(frames<1680 || frames>(n-pos)/2 || (root && (root<50 || root>2000))) return false;
        b.slices[i]={p+pos,frames,root};
        pos+=frames*2;
    }
    if(pos!=n) return false;
    out=b;
    return true;
}
}
