// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "bank.h"
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace a1 {
// VCA1 little endian. All offsets in Clip are frames relative to the PCM tail.
// Read-only image: no pointers, no SDK ABI and no allocation on the device.
constexpr uint32_t address = 0x12300000, capacity = 13*1024*1024;
constexpr uint32_t magic = 0x31414356, rate = 48000;
constexpr int slots = 16, stride = 5760, heads = slots*3840;
struct Header {
    uint32_t tag, sample_rate, frames, crc;
    uint32_t lengths[slots];
    fixed::Clip clips[fixed::pitchLayers][slots];
    float detail[slots][stride];
};
static_assert(sizeof(fixed::Clip)==20 && fixed::pitchLayers==18 && sizeof(Header)==374480);
constexpr size_t max_frames = (capacity-sizeof(Header))/2;

inline uint32_t checksum(const void* src, size_t bytes, uint32_t seed=0) {
    uint32_t lut[256];
    for (uint32_t i=0;i<256;i++) {
        uint32_t x=i;
        for (int j=0;j<8;j++) x=(x>>1)^((x&1)?0xedb88320u:0u);
        lut[i]=x;
    }
    const auto* p=static_cast<const uint8_t*>(src);
    uint32_t x=~seed;
    while(bytes--) x=lut[(x^*p++)&255]^(x>>8);
    return ~x;
}

inline bool valid(const void* base, size_t available) {
    if(!base || (reinterpret_cast<uintptr_t>(base)&3) || available<sizeof(Header)) return false;
    const Header& h=*static_cast<const Header*>(base);
    if(h.tag!=magic || h.sample_rate!=rate || h.frames<=heads || h.frames>max_frames) return false;
    size_t bytes=sizeof(Header)+2*h.frames;
    if (bytes>available || checksum(h.lengths,bytes-16)!=h.crc) return false;
    for (auto n:h.lengths) if(n>stride) return false;
    for(const auto& layer:h.clips) for(const auto& c:layer)
        if(c.offset<heads || c.offset>int(h.frames) || c.length<5 ||
           c.length>int(h.frames)-c.offset || c.start<480 || c.end<=c.start ||
           c.end>c.length-4 || !(c.gain>0 && c.gain<1000)) return false;
    for(const auto& row:h.detail) for(float v:row)
        if(!(v>=-.32f && v<=.32f)) return false;
    return true;
}
}
