// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstdint>
namespace fixed {
struct Clip {int offset, length, start, end; float gain;};
#ifdef VOCO_SAMPLER
// Windows keeps the original G2/G3/G4/G5 at indices 2, 6, 10 and 14.
constexpr int pitchLayers=18, firstKey=37, keyStep=3;
struct Attack {int offset, length, anchor; float root;};
extern const Attack attacks[16];
#else
constexpr int pitchLayers=4, firstKey=43, keyStep=12;
#endif
constexpr int rootKey(int layer){return firstKey+keyStep*layer;}
extern const Clip clips[pitchLayers][16];
extern const int16_t pcm[];
extern const int frames;
}
