CXXFLAGS ?= -std=c++17 -O3 -Wall -Wextra
prototype/engine.so: dsp/engine.cpp dsp/engine.h dsp/input.h dsp/sustain.h dsp/vocoder.h
	$(CXX) $(CXXFLAGS) -fPIC -shared $< -o $@

.PHONY: test
test: prototype/engine.so
	python -m unittest discover -s prototype -v

# The first sampler build uses the public fixtures only if no local bank
# exists. Subsequent builds never replace a preprocessed user bank.
.PHONY: sampler-test windows seed3 workbench
sampler/build/bank.cpp:
	python desktop/fixtures.py
	cd sampler && python prepare.py ../desktop/build/fixtures

sampler/build/test: sampler/test.cpp sampler/build/bank.cpp sampler/player.h sampler/bank.h dsp/input.h dsp/vocoder.h $(wildcard sampler/third_party/bellows/*.h sampler/third_party/bellows/*/*.h)
	$(CXX) $(CXXFLAGS) -Isampler -Isampler/third_party sampler/test.cpp sampler/build/bank.cpp -o $@

sampler-test: sampler/build/test
	$< </dev/null

windows: sampler/build/bank.cpp
	$(MAKE) -C sampler -f windows.mk

seed3: sampler/build/bank.cpp
	$(MAKE) -C sampler

workbench:
	$(MAKE) -C desktop

.PHONY: slice-test
slice-test:
	$(MAKE) -C sampler -f slice-test.mk check
