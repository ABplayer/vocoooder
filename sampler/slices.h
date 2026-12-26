// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "bank.h"
#include <atomic>
#include <filesystem>
#include <string>
#include <vector>

namespace slices {
constexpr int rate=48000, hop=240, minimum=3840, margin=1680, maxFrames=60*rate, maxSlots=16;
using Audio=std::vector<float>;
struct Error { std::wstring why; };
struct Cut {
    int begin=0, end=0, center=0; // 48 kHz frames, exclusive end
    float root=0, clarity=0;
    int stableMs=0, octave=0;
    bool usable() const { return root>=75 && root<=950 && clarity>=.47f && stableMs>=40; }
};
struct Project {
    Audio audio;
    std::vector<Cut> cuts;
    bool clipped=false, channelFallback=false;
};
struct Bank {
    Audio data;
    fixed::Clip zones[4][16]{};
    int count=0;
};
void analyze(const Audio&, Cut&, int preferred=-1);
std::vector<Cut> detect(const Audio&, int gapMs);
Project load(const std::filesystem::path&, int gapMs);
void save(const Project&, const std::filesystem::path&);
Bank render(const Project&, std::atomic<int>* progress=nullptr);
Audio audition(const Project&, int index, float hz);
}
