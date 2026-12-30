#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Run on macOS with Xcode Command Line Tools after generating the desktop PCM bank.
set -euo pipefail
cd "$(dirname "$0")/.."
test -f sampler/build/desktop-bank.cpp || { echo 'Missing PCM bank. See macos/README.md.'; exit 1; }
python3 macos/deps.py
make -C desktop build/miniaudio.h
make -C sampler -f world.mk build/world.ready
version="$(cat VERSION)"
export MACOSX_DEPLOYMENT_TARGET=12.0
for arch in arm64 x86_64; do
    flags=(-arch "$arch" -O2 -DMA_NO_DEVICE_IO -Idesktop/build)
    xcrun clang "${flags[@]}" -c desktop/backend.c -o "macos/build/decoder-$arch.o"
    xcrun clang++ "${flags[@]}" -std=c++17 -DVOCO_SAMPLER "-DVOCO_VERSION=\"$version\"" \
        -Isampler -Isampler/third_party -Imacos/build -Isampler/build/World/src \
        macos/main.mm sampler/{desktop,slices,render}.cpp sampler/build/desktop-bank.cpp \
        sampler/build/World/src/{cheaptrick,common,d4c,fft,matlabfunctions,synthesis}.cpp \
        "macos/build/decoder-$arch.o" -framework AppKit -framework QuartzCore \
        -Lmacos/build -lportaudio -Wl,-rpath,@executable_path/../Frameworks -o "macos/build/$arch"
done
xcrun lipo -create macos/build/{arm64,x86_64} -output macos/build/Vocoooder
python3 macos/bundle.py
app=macos/build/Vocoooder.app
codesign -f -s - "$app/Contents/Frameworks/libportaudio.dylib"
codesign -f -s - "$app"
codesign --verify --deep --strict "$app"
