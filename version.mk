# SPDX-License-Identifier: GPL-2.0-only
# Included by both Windows builds and the Seed3 application.
VOCO_VERSION_FILE := $(dir $(lastword $(MAKEFILE_LIST)))VERSION
VOCO_VERSION := $(strip $(file <$(VOCO_VERSION_FILE)))
ifeq ($(VOCO_VERSION),)
$(error Missing version in $(VOCO_VERSION_FILE))
endif
