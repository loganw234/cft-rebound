# SPDX-License-Identifier: GPL-3.0-or-later
#
# Building a REBOUND program against an INSTALLED cft-rebound.
#
# This is a normal REBOUND program's makefile with the cft-rebound lines
# added, and they are marked below. There are two ways in and they are
# different libraries, so copy the pair that matches the one you want:
# CFLAGS plus CFTLIBS for the subprocess API (roundtrip.c), CFLAGS plus
# DROPINLIBS for the registered integrator (dropin.c).
#
#   make PREFIX=/usr/local
#   ./roundtrip
#   ./dropin
#
# If REBOUND itself is not installed system-wide, say where it is:
#
#   make PREFIX=/usr/local \
#        REBOUND_INCLUDE=../third_party/rebound/src \
#        REBOUND_LIB=../build/librebound.a
#
# (The repository root's `make example` does exactly that, and runs it.)
#
# A PREFIX with a space in it is not supported here. make holds the space,
# but the -I$(PREFIX)/include and -L$(PREFIX)/lib below go to the shell
# unquoted, so it splits each at the space: the compiler is handed
# -I.../sp and a stray ace/inst/include, and the build stops at
# "cft_rebound.h: No such file or directory" (MEASURED, round 6, R5, with
# PREFIX=<scratch>/sp ace/inst on the Windows desktop). In a tree under such
# a path, give a relative PREFIX without one, as the repository root's
# `make example` does.

CC      ?= gcc
PREFIX  ?= /usr/local
CFLAGS  ?= -O2
CSTD    := -std=c99

# Your own REBOUND. Leave REBOUND_INCLUDE empty and REBOUND_LIB at
# -lrebound if it is installed where the compiler already looks.
REBOUND_INCLUDE ?=
REBOUND_LIB     ?= -lrebound

# ---- the two lines a cft-rebound user adds ------------------------
CFLAGS  += -I$(PREFIX)/include
CFTLIBS += -L$(PREFIX)/lib -lcft_rebound -lcft
# -------------------------------------------------------------------
# The other way in: the registered integrator, in this process. Same
# shape, a different library.
DROPINLIBS += -L$(PREFIX)/lib -lcft_ias15 -lcft

ifeq ($(OS),Windows_NT)
  EXE     := .exe
  # librebound is linked statically here, so rebound.h must not mark
  # its API dllimport. Your own build already handles this its own way.
  CFLAGS  += -DBUILDINGLIBREBOUND
  # winpthreads linked static, as `make install`'s printed lines have it:
  # the drop-in's clock_gettime() comes from winpthreads, and its DLL,
  # libwinpthread-1.dll, is on no search path outside a MINGW64 shell.
  SYSLIBS := -lws2_32 -l:libwinpthread.a
else
  EXE     :=
  SYSLIBS := -lm
endif

# ---- a third line, if libcft was built for a card -----------------
# An XRT build of libcft carries a C++ backend, and linking against it
# needs the XRT runtime. Without this the link fails on undefined
# std:: and xrt:: symbols, which names neither the cause nor the fix.
# Sourcing XRT's own setup.sh sets XILINX_XRT and that is the signal;
# XRT=0 turns it off for a software-only libcft in a shell that happens
# to have XRT sourced. Copy this block too if your libcft has the card
# backend in it.
ifneq ($(OS),Windows_NT)
  ifneq ($(XILINX_XRT),)
    XRT ?= 1
  endif
  XRT ?= 0
  ifeq ($(XRT),1)
    SYSLIBS += -L$(XILINX_XRT)/lib -lxrt_coreutil -lstdc++ -lpthread -luuid
  endif
endif
# -------------------------------------------------------------------

# ---- or this one, if libcft was built for a GPU (HIP=1) -----------
# A HIP build of libcft carries a C++ backend as well, which needs the GPU
# runtime: libamdhip64 on ROCm, the CUDA runtime under HIP's NVIDIA layer.
# These are the lines `make HIP=1 install` prints after -lrebound. Nothing
# in the environment says libcft has it, so it is HIP=1 by hand, with
# HIP_ROOT, HIP_PLATFORM and HIP_CUDA as libcft was built (the defaults are
# the root Makefile's, and its `make HIP=1 example` passes on whichever of
# them its own command line set).
# Without it the link fails on undefined std:: symbols from backend_hip.o
# (MEASURED, round 6, R6). Linux only, as the GPU path is.
ifneq ($(OS),Windows_NT)
  HIP ?= 0
  ifeq ($(HIP),1)
    HIP_ROOT     ?= /opt/rocm
    HIP_PLATFORM ?= amd
    HIP_CUDA     ?= /usr/local/cuda
    ifeq ($(HIP_PLATFORM),nvidia)
      SYSLIBS += -L$(HIP_CUDA)/lib64 -Wl,-rpath,$(HIP_CUDA)/lib64 -lcudart -lstdc++ -lpthread -ldl -lrt
    else
      SYSLIBS += -L$(HIP_ROOT)/lib -Wl,-rpath,$(HIP_ROOT)/lib -lamdhip64 -lstdc++
    endif
  endif
endif
# -------------------------------------------------------------------

INC := $(if $(REBOUND_INCLUDE),-I$(REBOUND_INCLUDE),)

.PHONY: all clean
all: roundtrip$(EXE) dropin$(EXE)

roundtrip$(EXE): roundtrip.c
	$(CC) $(CSTD) $(CFLAGS) $(INC) -o $@ $< $(CFTLIBS) $(REBOUND_LIB) $(SYSLIBS)

dropin$(EXE): dropin.c
	$(CC) $(CSTD) $(CFLAGS) $(INC) -o $@ $< $(DROPINLIBS) $(REBOUND_LIB) $(SYSLIBS)

clean:
	rm -f roundtrip roundtrip.exe dropin dropin.exe dropin_checkpoint.bin
