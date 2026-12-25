// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <cstdint>
namespace fixed {
struct Clip {int offset, length, start, end; float gain;};
extern const Clip clips[4][16];
extern const int16_t pcm[];
extern const int frames;
}
