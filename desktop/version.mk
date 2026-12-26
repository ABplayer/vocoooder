# SPDX-License-Identifier: GPL-2.0-only
# Both Windows builds are one level below the repository root.
include ../version.mk
VERSION_FLAGS = -DVOCO_VERSION=\"$(VOCO_VERSION)\"
VERSION_OBJ = build/version-$(VOCO_VERSION).o
# Windows requires numeric version tuples even for prerelease builds.
# Keep the exact VERSION string in the UI, reports and string resources.
VOCO_NUMERIC_VERSION := $(patsubst beta%,%,$(VOCO_VERSION))
ifneq ($(filter beta%,$(VOCO_VERSION)),)
VERSION_RC_FLAGS += -DVOCO_PRERELEASE
endif
comma := ,
$(VERSION_OBJ): ../desktop/version.rc ../desktop/version.mk ../version.mk $(VOCO_VERSION_FILE)
	mkdir -p build
	$(CROSS)windres --preprocessor=$(CC) --preprocessor-arg=-E --preprocessor-arg=-xc \
	    -DVOCO_RELEASE=$(VOCO_VERSION) -DVOCO_NUMBERS=$(subst .,$(comma),$(VOCO_NUMERIC_VERSION)),0 \
	    $(VERSION_RC_FLAGS) $< $@
