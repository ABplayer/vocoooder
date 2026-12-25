.DEFAULT_GOAL := all
include version.mk
CROSS ?= x86_64-w64-mingw32-
CC = $(CROSS)gcc
CXX = $(CROSS)g++
BANK ?= build/fixtures
DEMO ?= build/fixtures/pluck.wav
CPPFLAGS = -Ibuild -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00
.PHONY: all
all: build/Vocoooder.exe

build:
	mkdir -p build
build/miniaudio.h: | build
	curl -fsSL https://raw.githubusercontent.com/mackron/miniaudio/0.11.22/miniaudio.h -o $@.tmp
	echo '9019743287e443c55e5737a7297f38e5e358561701d6db2d905afb114390c410  $@.tmp' | sha256sum -c -
	mv $@.tmp $@
build/backend.o: backend.c audio.h build/miniaudio.h
	$(CC) $(CPPFLAGS) -O2 -c $< -o $@
build/fixtures/bank.json build/fixtures/pluck.wav &: fixtures.py | build
	python fixtures.py
.PHONY: force-assets
build/assets.o: assets.rc force-assets assets.py $(BANK)/bank.json $(DEMO) | build
	python assets.py "$(BANK)" "$(DEMO)"
	$(CROSS)windres --preprocessor=$(CC) --preprocessor-arg=-E --preprocessor-arg=-xc $< $@
build/Vocoooder.exe: $(VERSION_OBJ) main.cpp ../dsp/bank.hpp studio.hpp report.hpp audio.h ../dsp/engine.h ../dsp/input.h ../dsp/sustain.h ../dsp/vocoder.h ../dsp/engine.cpp build/backend.o build/assets.o
	$(CXX) $(VERSION_FLAGS) $(CPPFLAGS) -std=c++17 -Wall -Wextra -O3 -static -s -municode -mwindows main.cpp ../dsp/engine.cpp build/backend.o build/assets.o $(VERSION_OBJ) -o $@ -lgdi32 -lcomctl32 -lshell32 -lole32 -luuid -lcomdlg32
