# SPDX-License-Identifier: GPL-2.0-only
CROSS ?= x86_64-w64-mingw32-
CC = $(CROSS)gcc
CXX = $(CROSS)g++
.DEFAULT_GOAL := all
VERSION_RC_FLAGS = -DVOCO_SAMPLER
include ../desktop/version.mk
include world.mk
APP = build/Vocoooder-$(VOCO_VERSION).exe
.PHONY: all
all: $(APP)
FLAGS = -I. -Ithird_party -I../desktop/build -I$(WORLD) -DVOCO_SAMPLER -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00 -std=c++17 -O3 -Wall -Wextra
LIBS = -lgdiplus -lshlwapi -lgdi32 -lcomctl32 -lshell32 -lole32 -luuid -lcomdlg32
WORLD_OBJS = $(patsubst $(WORLD)/%.cpp,build/win-world-%.o,$(WORLD_CPP))
OBJS = build/art.o build/win-main.o build/win-desktop.o build/win-bank.o build/win-slices.o build/win-render.o $(WORLD_OBJS)
$(APP): $(VERSION_OBJ) $(OBJS) ../desktop/build/backend.o
	$(CXX) -static -s -municode -mwindows $^ -o $@ $(LIBS)
build/win-world-%.o: build/world.ready
	$(CXX) -std=c++17 -O3 -I$(WORLD) -c $(WORLD)/$*.cpp -o $@
build/win-bank.o: build/desktop-bank.cpp bank.h
	$(CXX) $(FLAGS) -c $< -o $@
build/win-main.o: ../desktop/main.cpp ../VERSION ../desktop/build/backend.o editor.hpp desk.hpp scene.hpp
	$(CXX) $(VERSION_FLAGS) $(FLAGS) -MMD -c $< -o $@
build/win-render.o: build/world.ready
build/win-slices.o: ../desktop/build/backend.o
build/win-%.o: %.cpp slices.h
	$(CXX) $(FLAGS) -MMD -c $< -o $@
../desktop/build/backend.o: ../desktop/audio.h ../desktop/backend.c
	$(MAKE) -C ../desktop build/backend.o CC=$(CC)
-include $(wildcard build/win-*.d)
build/art.o: art/studio.rc art/pavilion.jpg art/inter.ttf art/inter-semi.ttf art/cormorant.ttf art/inter-OFL.txt art/cormorantgaramond-OFL.txt
	mkdir -p build
	$(CROSS)windres --preprocessor=$(CC) --preprocessor-arg=-E --preprocessor-arg=-xc $< $@
