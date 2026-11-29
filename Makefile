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

AMIBERRY = amiberry --model A500 -G \
	-r $(HOME)/Amiberry/ROMs/amiga-os-130.rom \
	-W HD0:$(HOME)/Amiberry/HardDrives/workbench-135.hdf \
	-m DRIVE:$(CURDIR)

run: dpaint
	$(AMIBERRY)

# Same machine, but with Amiberry's built-in UAE debugger. Run this from a
# terminal: with --log the debugger console reads from stdin and writes to
# stdout, so the shell you launch it from becomes the ">" debugger prompt.
#   use_debugger        enable the debugger (no hotkey is bound by default;
#                       break in with `tools/amictl DEBUG_ACTIVATE`)
#   segtracker          track LoadSeg, so hunk bases are reported and can be
#                       added to the offsets in build/dpaint.map
#   log_illegal_mem     log reads/writes outside mapped memory
debug: dpaint build/dpaint.map
	$(AMIBERRY) --log \
		-s use_debugger=true \
		-s debugging_features=segtracker \
		-s log_illegal_mem=true

# Symbol map for the debugger. vc strips symbols, so link a second, unstripped
# copy through vlink directly; the CODE offsets here plus the segtracker base
# are the addresses to feed to SET_BREAKPOINT / DISASSEMBLE.
build/dpaint.map: $(OBJS) | build
	$(VBCC)/bin/vlink -bamigahunk -x -Bstatic -Cvbcc -nostdlib -Z -mrel \
		$(VBCC)/targets/m68k-kick13/lib/startup.o $(OBJS) \
		-lamiga -L$(VBCC)/targets/m68k-kick13/lib -lvc \
		-M -o build/dpaint.sym > $@

map: build/dpaint.map

clean:
	rm -rf build dpaint

.PHONY: run debug map clean hostcheck

# Host syntax check with stub Amiga headers (compat/fakeos). No NDK needed.
# gcc is the cross-check: it rejects K&R and implicit declarations that
# vbcc tolerates. See docs/audit/host-stub-headers.md.
HOSTCC      ?= gcc
HOSTINCLUDE ?= compat/fakeos

hostcheck:
	./tools/hostcheck.sh
