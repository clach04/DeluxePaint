#!/bin/sh
# Host build: src/*.c + compat/portable/*.c + compat/lattice.c -> build/dpaint.exe
# Reproducible recipe. Replaces the stale build recipe in
# docs/audit/NEXT-SESSION.md (which linked src-only objects and failed).
#
# Layout (everything generated lives under build/, which is gitignored):
#   build/host-objs/src/<name>.o        src/*.c, force-included stubs
#   build/host-objs/portable/p_<name>.o compat/portable/*.c, no force-includes
#   build/host-objs/lattice.o           compat/lattice.c, force-included stubs
#   build/host-objs/prism_src.o         copy of prism.o, main renamed SrcMain
#   compat/iff/*.h                      shared, pristine BE (seam swaps in src/)
#
# Usage:
#   sh tools/build-host.sh            # clean rebuild + link build/dpaint.exe
#   sh tools/build-host.sh --test     # also build the _test harnesses that
#                                     # have a main() (blitter, pool, dupfree)
#
# PATH: gcc/gmake live in the Strawberry Perl portable tree. If gcc is not
# on PATH this script adds it; set PATH yourself to override.
#
# Flags (from NEXT-SESSION.md, measured):
#   -Isrc -Icompat -Icompat/fakeos. src/ and compat/lattice.c
#   force-include amiga-stubs.h + __chip.h (+ printf-stub.h except lattice.c,
#   which includes stdio.h itself). compat/portable/*.c: no force-includes.
set -e
export PATH="/c/compilers/strawberry-perl-5.38.2.2-64bit-portable/c/bin:$PATH"
command -v gcc >/dev/null 2>&1 || { echo "build-host: gcc not on PATH" >&2; exit 1; }

ROOT=$(dirname "$0")/..
cd "$ROOT"

OBJ=build/host-objs
INC="-Isrc -Icompat -Icompat/fakeos"
BASE="-O1 -DDOWB -DPORTABLE_HOST -m64 -mwindows"
STUBS="-include compat/fakeos/amiga-stubs.h -include compat/fakeos/__chip.h"

# iff.h stays pristine BE (shared with vbcc). LE-native hosts swap
# ckID/ckSize/BMHD at the src seams under __BYTE_ORDER__ guards
# (sites 5-7, hash:341cdea8); no generated header copies remain.

rm -rf "$OBJ"
mkdir -p "$OBJ/src" "$OBJ/portable"

echo "build-host: src/*.c"
# __chip blocks carry LE-swapped literal branches in src/ under
# __BYTE_ORDER__ guards (site 4); iff seams likewise (sites 5-7).
# ShiftKey/Ctrl: exec/types.h BOOL is short under !OSAPI_H (site 3).
# No generated src copies remain; compile src/*.c directly.
for f in src/*.c; do
  b=$(basename "$f" .c)
  gcc -c $BASE $INC $STUBS -include compat/fakeos/printf-stub.h \
      -o "$OBJ/src/$b.o" "$f"
done

echo "build-host: compat/portable/*.c (non-test)"
for f in compat/portable/*.c; do
  case "$f" in *_test.c) continue ;; esac
  b=$(basename "$f" .c)
  gcc -c $BASE $INC -o "$OBJ/portable/p_$b.o" "$f"
done

echo "build-host: compat/lattice.c"
gcc -c $BASE $INC $STUBS -o "$OBJ/lattice.o" compat/lattice.c

echo "build-host: prism main -> SrcMain"
cp "$OBJ/src/prism.o" "$OBJ/prism_src.o"
objcopy --redefine-sym main=SrcMain "$OBJ/prism_src.o"

# Link list: every src object except prism.o (replaced by prism_src.o),
# plus lattice, plus the portable objects. No duplicates, no stale objects:
# the output dir was just recreated emptily.
ls "$OBJ"/src/*.o | grep -v '/prism\.o$' > /tmp/build-host-objs.txt
ls "$OBJ"/portable/*.o >> /tmp/build-host-objs.txt
echo "$OBJ/lattice.o" >> /tmp/build-host-objs.txt
echo "$OBJ/prism_src.o" >> /tmp/build-host-objs.txt

echo "build-host: link build/dpaint.exe"
gcc -mwindows -o build/dpaint.exe @/tmp/build-host-objs.txt -lgdi32 -luser32 -lcomdlg32
ls -l build/dpaint.exe

if [ "$1" = "--test" ]; then
  echo "build-host: test harnesses"
  TINC="-Isrc -Icompat -Icompat/fakeos"
  gcc -O1 -DDOWB -DPORTABLE_HOST -m64 $TINC -o build/blitter_test.exe \
      compat/portable/blitter_test.c compat/portable/blitter.c \
      compat/portable/mem.c
  gcc -O1 -DDOWB -DPORTABLE_HOST -m64 $TINC -o build/pool_test.exe \
      compat/portable/pool_test.c compat/portable/input.c \
      compat/portable/mem.c compat/portable/display.c compat/portable/gfx.c \
      compat/portable/blitter.c compat/portable/font.c compat/portable/exec.c -lgdi32 -luser32
  gcc -O1 -DDOWB -DPORTABLE_HOST -m64 $TINC -o build/dupfree_test.exe \
      compat/portable/dupfree_test.c compat/portable/input.c \
      compat/portable/mem.c compat/portable/display.c compat/portable/gfx.c \
      compat/portable/blitter.c compat/portable/font.c compat/portable/exec.c -lgdi32 -luser32
  gcc -O1 -DDOWB -DPORTABLE_HOST -m64 $TINC -o build/font_test.exe \
      compat/portable/font_test.c compat/portable/font.c \
      compat/portable/gfx.c compat/portable/blitter.c \
      compat/portable/mem.c -lgdi32 -luser32
  gcc -O1 -DDOWB -DPORTABLE_HOST -m64 $TINC -o build/gfx_test.exe \
      compat/portable/gfx_test.c compat/portable/gfx.c \
      compat/portable/blitter.c compat/portable/mem.c \
      compat/portable/font.c -lgdi32 -luser32
  gcc -c -O1 -DDOWB -DPORTABLE_HOST -m64 $TINC \
      -include compat/fakeos/amiga-stubs.h -include compat/fakeos/__chip.h \
      -include compat/fakeos/printf-stub.h \
      -o build/mousebut_test.o src/mousebut.c
  gcc -O1 -DDOWB -DPORTABLE_HOST -m64 $TINC -o build/input_test.exe \
      compat/portable/input_test.c compat/portable/input.c \
      compat/portable/mem.c compat/portable/display.c compat/portable/gfx.c \
      compat/portable/blitter.c compat/portable/font.c compat/portable/exec.c \
      build/mousebut_test.o -lgdi32 -luser32
  echo "build-host: built blitter_test.exe pool_test.exe dupfree_test.exe font_test.exe gfx_test.exe input_test.exe"
fi
echo "build-host: OK"
