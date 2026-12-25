# SPDX-License-Identifier: GPL-2.0-only
include ../version.mk
TARGET = Vocoooder-Seed3-$(VOCO_VERSION)
LIBDAISY_DIR ?= ../../libDaisy
APP_TYPE = BOOT_QSPI
CPP_STANDARD = -std=gnu++17
OPT = -O3
CPP_SOURCES = main.cpp build/bank.cpp
C_INCLUDES = -I. -Ithird_party
SYSTEM_FILES_DIR = $(LIBDAISY_DIR)/core
include $(SYSTEM_FILES_DIR)/Makefile
