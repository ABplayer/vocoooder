# SPDX-License-Identifier: GPL-2.0-only
# WORLD sources from the same release as the offline pyworld binding.
WORLD = build/World/src
WORLD_CPP = $(addprefix $(WORLD)/,cheaptrick.cpp common.cpp d4c.cpp fft.cpp matlabfunctions.cpp synthesis.cpp)
WORLD_SHA = 1b93e53cddb67a0e4faa34d6cf919ac6c662feb1c8c0ed901d71b595ab396aa3
WORLD_URL = https://files.pythonhosted.org/packages/a5/0f/c78d631ffbb4c1aaebf80ff2bf9e791213b381dbe404f9ce1a3eb3672931/pyworld-0.3.5.tar.gz
build/world.tar.gz:
	mkdir -p build
	curl -fsSL $(WORLD_URL) -o $@.tmp
	echo '$(WORLD_SHA)  $@.tmp' | sha256sum -c -
	mv $@.tmp $@
build/world.ready: build/world.tar.gz world.mk
	echo '$(WORLD_SHA)  $<' | sha256sum -c -
	tar -xzf $< -C build --strip-components=2 pyworld-0.3.5/lib/World/src pyworld-0.3.5/lib/World/LICENSE.txt
	cmp third_party/world/LICENSE.txt build/World/LICENSE.txt
	touch $@
