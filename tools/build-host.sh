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
#   build/s5/iff/packer.h               generated (see below); -Ibuild/s5 first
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
#   -Ibuild/s5 -Isrc -Icompat -Icompat/fakeos. -Ibuild/s5 MUST come first:
#   packerf.c includes "iff/packer.h" and both compat/iff/packer.h (broken)
#   and build/s5/iff/packer.h (fixed) match, so search order decides. src/
#   and compat/lattice.c
#   force-include amiga-stubs.h + __chip.h (+ printf-stub.h except lattice.c,
#   which includes stdio.h itself). compat/portable/*.c: no force-includes.
set -e
export PATH="/c/compilers/strawberry-perl-5.38.2.2-64bit-portable/c/bin:$PATH"
command -v gcc >/dev/null 2>&1 || { echo "build-host: gcc not on PATH" >&2; exit 1; }

ROOT=$(dirname "$0")/..
cd "$ROOT"

OBJ=build/host-objs
INC="-Ibuild/s5 -Isrc -Icompat -Icompat/fakeos"
BASE="-O1 -DDOWB -DPORTABLE_HOST -m64 -mwindows"
STUBS="-include compat/fakeos/amiga-stubs.h -include compat/fakeos/__chip.h"

# packerf.c: compat/iff/packer.h declares PackRow with implicit int, but
# src/packerf.c defines it as LONG. The host compiles against a generated
# copy with the return type fixed; src/ and compat/ iff/ are untouched.
mkdir -p build/s5/iff
sed 's|^extern PackRow(|extern LONG PackRow(|' compat/iff/packer.h > build/s5/iff/packer.h
grep -q '^extern LONG PackRow(' build/s5/iff/packer.h || {
  echo "build-host: PackRow fix did not apply to generated packer.h" >&2; exit 1; }

rm -rf "$OBJ"
mkdir -p "$OBJ/src" "$OBJ/portable"

echo "build-host: src/*.c"
# __chip SHORT/UWORD data blocks (icons, sprites, pen strip) hold
# big-endian words consumed BYTEWISE (BltTemplate, plane pointers).
# On this little-endian host the literals must be byte-swapped in a
# generated copy or the images garble (measured: panel icons).
# tools/byteswap-chip.pl does exactly the __chip blocks; src/ untouched.
mkdir -p build/gen
for f in src/*.c; do
  b=$(basename "$f" .c)
  srcfile="$f"
  if grep -qE '__chip[[:space:]]+(short|SHORT|UWORD|USHORT)[[:space:]]' "$f"; then
    perl tools/byteswap-chip.pl "$f" > "build/gen/$b.c"
    srcfile="build/gen/$b.c"
  fi
  # keyjunk.c defines ShiftKey/Ctrl as SHORT (16-bit); paintw.c and
  # chproc.c declare them extern BOOL (int, 32-bit) on the Amiga
  # where BOOL==SHORT-size. On this host BOOL is int, so the read
  # spans ShiftKey+AltKey (0x10001) and !ShiftKey never fires once
  # Alt was touched: Constrain() locks an axis forever (measured:
  # axis_vertlock trace, shift=65536/65537). Patch the generated
  # copy only; src/ untouched.
  if grep -qE 'extern[[:space:]]+BOOL[[:space:]]+(ShiftKey|Ctrl)' src/*.c 2>/dev/null; then
    case "$b" in
      paintw|chproc)
        sed -e 's/extern BOOL ShiftKey, Ctrl;/extern SHORT ShiftKey, Ctrl;/' \
            -e 's/extern BOOL Ctrl;/extern SHORT Ctrl;/' \
            "$srcfile" > "build/gen/$b.c"
        grep -qE 'extern[[:space:]]+SHORT[[:space:]]+(ShiftKey|Ctrl)' "build/gen/$b.c" || {
          echo "build-host: SHORT extern patch did not apply to $b" >&2; exit 1; }
        srcfile="build/gen/$b.c"
        ;;
    esac
  fi
  gcc -c $BASE $INC $STUBS -include compat/fakeos/printf-stub.h \
      -o "$OBJ/src/$b.o" "$srcfile"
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
gcc -mwindows -o build/dpaint.exe @/tmp/build-host-objs.txt -lgdi32 -luser32
ls -l build/dpaint.exe

if [ "$1" = "--test" ]; then
  echo "build-host: test harnesses"
  TINC="-Ibuild/s5 -Isrc -Icompat -Icompat/fakeos"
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
  echo "build-host: built blitter_test.exe pool_test.exe dupfree_test.exe font_test.exe gfx_test.exe"
fi
echo "build-host: OK"
