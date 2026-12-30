# SPDX-License-Identifier: GPL-2.0-only
# Run in sampler/ after make slice-test and make desktop-test.
include world.mk
build/mac-test: ../macos/test.cpp ../macos/session.hpp ../desktop/studio.hpp desktop.cpp slices.cpp render.cpp build/desktop-bank.cpp build/world.ready build/decoder.o
	$(CXX) -std=c++17 -O2 -pthread -DVOCO_SAMPLER -DVOCO_VERSION=\"$(shell cat ../VERSION)\" -I. -Ithird_party -Ibuild/World/src -I../desktop/build ../macos/test.cpp desktop.cpp slices.cpp render.cpp build/desktop-bank.cpp $(WORLD_CPP) build/decoder.o -o $@ -ldl
