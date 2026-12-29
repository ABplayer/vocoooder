# SPDX-License-Identifier: GPL-2.0-only
.DEFAULT_GOAL := check
include world.mk
CXXFLAGS = -DVOCO_SAMPLER -std=c++17 -O2 -Wall -Wextra -Ithird_party -I../desktop/build -I$(WORLD) -I.
.PHONY: check
check: build/test-slices
	python test_slices.py
../desktop/build/miniaudio.h:
	$(MAKE) -C ../desktop build/miniaudio.h
build/decoder.o: ../desktop/backend.c ../desktop/audio.h ../desktop/build/miniaudio.h
	mkdir -p build
	$(CC) -I../desktop/build -DMA_ENABLE_NULL -O2 -c $< -o $@
build/test-slices: slices.cpp render.cpp test_slices.cpp slices.h bank.h player.h articulation.h build/decoder.o build/world.ready
	$(CXX) $(CXXFLAGS) -Wno-missing-field-initializers test_slices.cpp slices.cpp render.cpp $(WORLD_CPP) build/decoder.o -o $@ -lm -lpthread -ldl
