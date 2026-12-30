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

sampler/build/desktop-bank.cpp:
	@if test -f sampler/build/bank.cpp; then echo "Windows uses a separate bank. Creating synthetic desktop fixtures. For private audio run prepare.py --desktop with your inputs."; fi
	$(MAKE) desktop-fixtures

.PHONY: desktop-fixtures
desktop-fixtures:
	@test ! -f sampler/build/desktop-bank.cpp || (echo "Desktop bank already present, keeping it"; exit 1)
	python desktop/fixtures.py
	cd sampler && python prepare.py ../desktop/build/fixtures --desktop

sampler/build/desktop-test: sampler/test.cpp sampler/build/desktop-bank.cpp sampler/player.h sampler/articulation.h sampler/bank.h dsp/input.h dsp/vocoder.h $(wildcard sampler/third_party/bellows/*.h sampler/third_party/bellows/*/*.h)
	$(CXX) $(CXXFLAGS) -DVOCO_SAMPLER -Isampler -Isampler/third_party sampler/test.cpp sampler/build/desktop-bank.cpp -o $@

.PHONY: desktop-test
desktop-test: sampler/build/desktop-test
	$< </dev/null

windows: sampler/build/desktop-bank.cpp
	$(MAKE) -C sampler -f windows.mk

seed3: sampler/build/bank.cpp
	$(MAKE) -C sampler

workbench:
	$(MAKE) -C desktop

.PHONY: slice-test
slice-test:
	$(MAKE) -C sampler -f slice-test.mk check

# SiFli-SDK's Python environment differs from the bank preparation venv.
NANO_BOARD := sf32lb52-nano_n16r16_hcpu
NANO_DIR := hardware/sifli
.PHONY: nano nano-test
nano: sampler/build/bank.cpp
	cd $(NANO_DIR)/project && scons --board=$(NANO_BOARD) -j4
	python $(NANO_DIR)/check_image.py $(NANO_DIR)/project/build_$(NANO_BOARD)

nano-test: sampler/build/bank.cpp
	$(CXX) $(CXXFLAGS) -Isampler -Isampler/third_party -I$(NANO_DIR)/src $(NANO_DIR)/test.cpp $(NANO_DIR)/src/engine.cpp sampler/build/bank.cpp -o sampler/build/nano-test
	sampler/build/nano-test

# A1 has its own flash map. Preserve the original four-zone bench target.
A1FLAGS = $(CXXFLAGS) -DVOCO_SAMPLER -Isampler -Isampler/third_party -I$(NANO_DIR)/src
A1DIR = $(NANO_DIR)/clarity/build_$(NANO_BOARD)
.PHONY: nano-a1 nano-a1-test
sampler/build/a1-export: $(NANO_DIR)/pack.cpp $(NANO_DIR)/src/voice_bank.h sampler/build/desktop-bank.cpp sampler/bank.h sampler/articulation.h
	$(CXX) $(A1FLAGS) $< sampler/build/desktop-bank.cpp -o $@

sampler/build/a1.bin: sampler/build/a1-export
	$< $@.part
	mv $@.part $@

nano-a1-test: sampler/build/a1.bin
	$(CXX) $(A1FLAGS) -DVOCO_PCM16 $(NANO_DIR)/test.cpp $(NANO_DIR)/src/engine.cpp -o sampler/build/a1-test
	$(CXX) $(A1FLAGS) $(NANO_DIR)/reference.cpp sampler/build/desktop-bank.cpp -o sampler/build/a1-reference
	sampler/build/a1-reference >sampler/build/a1-reference.raw
	sampler/build/a1-test $< sampler/build/a1-reference.raw

nano-a1: sampler/build/a1.bin
	cd $(NANO_DIR)/clarity && scons --board=$(NANO_BOARD) -j4
	cp $< $(A1DIR)/voice.bin
	python $(NANO_DIR)/check_image.py $(A1DIR)

.PHONY: example
example: sampler/build/example
sampler/build/example: examples/play.cpp sampler/build/desktop-bank.cpp sampler/player.h sampler/bank.h sampler/articulation.h dsp/input.h $(wildcard sampler/third_party/bellows/*.h sampler/third_party/bellows/*/*.h)
	$(CXX) $(CXXFLAGS) -DVOCO_SAMPLER -Isampler -Isampler/third_party $< sampler/build/desktop-bank.cpp -o $@
