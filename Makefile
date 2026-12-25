CXXFLAGS ?= -std=c++17 -O3 -Wall -Wextra
prototype/engine.so: dsp/engine.cpp dsp/engine.h dsp/input.h dsp/sustain.h dsp/vocoder.h
	$(CXX) $(CXXFLAGS) -fPIC -shared $< -o $@

.PHONY: test
test: prototype/engine.so
	python -m unittest discover -s prototype -v
