# The PS2 build of the same sample (docs/pc-target.md). From the repo root,
# with the TyraX toolchain on PATH and the engine built (make -C vendor/tyra/engine):
#   make -C vendor/tyra/pc/samples/hello ENGINEDIR=$PWD/vendor/tyra/engine \
#        TYRA_MAKEFILE=$PWD/vendor/tyra/Makefile.base
# then run bin/hello.elf in PCSX2 with host: file access on.
# Known issue: it boots and clears there but the meshes do not show yet
# (docs/backlog.md, "PC target: what is left").
TARGET      := hello.elf
ENGINEDIR	?= ../../../engine
TYRA_MAKEFILE ?= ../../../Makefile.base

SRCDIR      := src
INCDIR      := src
BUILDDIR    := obj
TARGETDIR   := bin
RESDIR      := res
SRCEXT      := cpp
VSMEXT		:= vsm
VCLEXT		:= vcl
VCLPPEXT	:= vclpp
DEPEXT      := d
OBJEXT      := o

CFLAGS      := -g
LIB         := -ltyra
LIBDIRS     := -L$(ENGINEDIR)/bin
INC         := -I$(INCDIR) -I$(ENGINEDIR)/inc
INCDEP      := -I$(INCDIR) -I$(ENGINEDIR)/inc

include $(TYRA_MAKEFILE)
