# SPDX-License-Identifier: GPL-2.0-only
CROSS ?= x86_64-w64-mingw32-
CC = $(CROSS)gcc
CXX = $(CROSS)g++
.DEFAULT_GOAL := all
VERSION_RC_FLAGS = -DVOCO_SAMPLER
include ../desktop/version.mk
APP = build/Vocoooder-$(VOCO_VERSION).exe
.PHONY: all
all: $(APP)
FLAGS = -I. -Ithird_party -I../desktop/build -DVOCO_SAMPLER -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00
$(APP): $(VERSION_OBJ) build/bank.cpp bank.h desktop.cpp player.h ../dsp/input.h ../dsp/vocoder.h ../dsp/engine.h ../desktop/main.cpp ../desktop/studio.hpp ../desktop/report.hpp ../desktop/build/backend.o
	$(CXX) $(VERSION_FLAGS) $(FLAGS) -std=c++17 -O3 -Wall -Wextra -static -s -municode -mwindows ../desktop/main.cpp desktop.cpp build/bank.cpp ../desktop/build/backend.o $(VERSION_OBJ) -o $@ -lgdi32 -lcomctl32 -lshell32 -lole32 -luuid -lcomdlg32
../desktop/build/backend.o: ../desktop/audio.h ../desktop/backend.c
	$(MAKE) -C ../desktop build/backend.o CC=$(CC)

$(APP): $(wildcard third_party/bellows/*.h third_party/bellows/*/*.h)
