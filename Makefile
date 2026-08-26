# Cross-compile DeluxePaint for AmigaOS (m68k) with vbcc.
#
# Requires the vbcc toolchain (vc, vasm, vlink) and the NDK 3.2 includes.
# Original build used Lattice C with BLink overlays (see src/prism.txt);
# this port links flat, no overlays.

VBCC ?= $(HOME)/vbcc
export VBCC

NDK    = $(VBCC)/NDK_3.2
# +kick13 (not +aos68k): DPaint targets Kickstart 1.x, and the default
# aos68k runtime assumes OS 2.0+.
CC     = $(VBCC)/bin/vc +kick13
CFLAGS = -c -O1 -DDOWB -Isrc -Icompat -I$(NDK)/Include_H -dontwarn=-1

SRCS := $(wildcard src/*.c)
OBJS := $(patsubst src/%.c,build/%.o,$(SRCS))
OBJS += $(patsubst compat/%.c,build/%.o,$(wildcard compat/*.c))

dpaint: $(OBJS)
	$(CC) -o $@ $(OBJS) -lamiga

build/%.o: src/%.c | build
	$(CC) $(CFLAGS) -o $@ $<

build/%.o: compat/%.c | build
	$(CC) $(CFLAGS) -o $@ $<

build:
	mkdir -p build

run: dpaint
	amiberry --model A500 -G -r $(HOME)/Amiberry/ROMs/amiga-os-130.rom -W HD0:$(HOME)/Amiberry/HardDrives/workbench-135.hdf -m DRIVE:$(CURDIR)

clean:
	rm -rf build dpaint

.PHONY: run clean
