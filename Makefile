# SPDX-License-Identifier: MIT
# Use the locally bootstrapped BlocksDS SDK, or override via environment.
LOCAL_WF := $(CURDIR)/toolchain/root/opt/wonderful
ifeq ($(wildcard $(LOCAL_WF)/toolchain/gcc-arm-none-eabi/bin/arm-none-eabi-gcc),)
WONDERFUL_TOOLCHAIN ?= /opt/wonderful
else
WONDERFUL_TOOLCHAIN ?= $(LOCAL_WF)
endif
BLOCKSDS ?= $(WONDERFUL_TOOLCHAIN)/thirdparty/blocksds/core
BLOCKSDSEXT ?= $(WONDERFUL_TOOLCHAIN)/thirdparty/blocksds/external
export PATH := $(WONDERFUL_TOOLCHAIN)/bin:$(PATH)
NAME := DSiMedia
# Keep the emulator-only mode out of the release binary and cache.
ifneq ($(findstring DSI_MEDIA_TEST_DS_MODE,$(EXTRA_DEFINES) $(DEFINES) $(CFLAGS)),)
ifneq ($(NAME),DSiMedia-Test)
$(error DSI_MEDIA_TEST_DS_MODE may be compiled only as NAME=DSiMedia-Test)
endif
endif
GAME_TITLE := DSiMedia
GAME_SUBTITLE := Photos & Music
GAME_AUTHOR := Abdulwahab Fanar
GAME_ICON := assets/icon.gif
ARM7ELF := arm7/build/arm7.elf
SOURCEDIRS := src
INCLUDEDIRS := src vendor/helix
LIBDIRS := $(BLOCKSDS)/libs/maxmod $(BLOCKSDS)/libs/libnds
LIBS := -lmm9 -lnds9 -lm
DEFINES += -DDM_HELIX_LC_ONLY -DUSE_DEFAULT_STDLIB $(EXTRA_DEFINES)
CFLAGS += -fwrapv
override SOURCES_C := $(sort $(wildcard src/*.c vendor/helix/mp3/*.c vendor/helix/aac/*.c vendor/helix/utils/*.c vendor/gallery/*.c))
include $(BLOCKSDS)/sys/default_makefiles/rom_arm9/Makefile

# Compile DSP kernels in ARM (not Thumb) to use ARM9's 32x32 multiply instructions.
$(BUILDDIR)/vendor/helix/%.c.o: CFLAGS += -marm

$(ROM): $(ARM7ELF) $(GAME_ICON)
$(ARM7ELF): arm7/source/main.c src/power_protocol.h arm7/Makefile
	$(MAKE) -C arm7 WONDERFUL_TOOLCHAIN="$(WONDERFUL_TOOLCHAIN)" BLOCKSDS="$(BLOCKSDS)"

.PHONY: clean-arm7
clean: clean-arm7
clean-arm7:
	$(MAKE) -C arm7 clean
