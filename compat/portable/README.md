# portable: the Amiga-shaped API the port implements

Headers here declare the same names `src/` already calls, with Amiga
struct shapes. The implementations are host code. `src/` is not edited;
it keeps including `<graphics/gfx.h>` and gets these declarations from
`compat/fakeos/`, which in v1 are the stub headers.

## Seams

| Seam | Header | Impl | State |
|---|---|---|---|
| S1 memory | `mem.h` | `mem.c` | done |
| S2 bitmap + blit | `gfx.h` | `gfx.c` | done, no text, no flood |
| S3 display | `display.h` | `display.c` | done, window + menus, no requester |
| S4 input | - | - | not started |
| S5 dos + fonts | - | - | not started |
| S6 exec + timer | - | - | not started |

## v1 shortcuts inside S2

- `Text` is a no-op; `TextLength` returns `len * 8` (topaz 8x8).
- `AreaEnd` records the polygon but does not fill it.
- `BltBitMap` handles depth 0 only.
- `AvailMem` returns a constant.

Fixed during step 2, all three found by the S3 bring-up:

- Pixel addressing dropped columns 8..15 of every 16-pixel group.
  `WritePixel`, `ReadPixel` and `BltBitMap` built a 16-bit mask
  `0x8000 >> (x & 15)` and truncated it with `>> 8`. Now byte-wide:
  `0x80 >> (x & 7)`.
- `BltTemplate` had identical if/else branches, so it ignored the
  template bits and behaved as `RectFill`. A set bit now sets and a
  clear bit clears.
- Row order has an owner: `BltBitMap` is a straight copy, plane row 0
  to plane row 0, and the flip to a top-down device surface happens in
  `PresentWindow` in `display.c`. That is the only place it happens.

`compat/portable/gfx_test.c` covers all three.

Each remaining shortcut is marked in the source. None is a stub: they
are v1 scope cuts, listed in `docs/audit/portable-v1-plan.md`.

## v1 shortcuts inside S3

- `ShowTitle` is a no-op: the v1 window keeps its title bar.
- `SetPointer` and `ClearPointer` are no-ops: no Amiga sprite becomes a
  Win32 cursor.
- `OnMenu` and `OffMenu` decode src/'s packed code as
  item=`code>>5`, menu=`code&31` (menu.c `ModeMINum` packs item high)
  and toggle that item inside its popup. Decoding `code>>5` as a
  top-level menu position greyed Picture/Mode at startup (measured).
- No requester. `AutoRequest`, `Request`, `InitRequester`,
  `ModifyIDCMP`, `PutDiskObject` and `GetPrefs` are not implemented;
  the three requesters stay a v1 cut.
- The screen is a 24bpp DIB, bottom-up, B,G,R per pixel, and
  `PresentWindow` expands plane 0 into it a scanline at a time. The
  Amiga BitMap stays 1bpp planar, so `src/` and the IFF code are
  unaffected. Palette-based paths do not work on this host and this is
  measured, not assumed: a top-down 1bpp DIB cannot be given a palette
  (`CreateDIBSection` fails with 87), and for an 8bpp DIB
  `CreatePalette` succeeds but `RealizePalette` returns 0 and
  `GetPaletteEntries` reports nothing, so the window renders with the
  default palette and colours come out wrong. Literal RGB is immune to
  all of it. Cost is 3x the DIB, 640*400*3 = 768000 bytes.
- Bottom-up (positive `biHeight`) so that Amiga plane row 0, the bottom
  row, is also DIB row 0. No flip anywhere. Two earlier versions put a
  flip in the harness and then in the present path and both produced a
  vertically mirrored image.
- `w->RPort` is declared `struct Layer *` but holds a `RastPort *`,
  because every `src/` use assigns it straight into a `RastPort*`.
  Reads must cast. `w->RPort->rp` is a type pun: it reads the
  `RastPort`'s first field (`BitMap`) as a `Layer *`, then the
  `BitMap`'s first field as a `RastPort *`.
- The window is 1bpp deep only. Multiscreen and the 32-colour modes
  are not wired. Real colour arrives with the viewport in a later step.

## osapi.h: the one Win32 collision file

`compat/portable/osapi.h` is included first in every portable `.c`
that includes `windows.h`. It defines `WIN32_LEAN_AND_MEAN` and renames
the eight Win32 calls that collide with Amiga names (`CloseWindow`,
`MoveWindow`, `SizeWindow`, `Draw`, `Text`, `Open`, `Read`, `Write`,
`Close`) so the portable headers can declare the Amiga prototypes.

`BYTE` and `WORD` are not renamed. `windows.h` typedefs them unsigned,
`compat/fakeos/exec/types.h` signed; the guard on those two typedefs in
`exec/types.h` (`#ifndef OSAPI_H`) is the other half. Renaming instead
only moves the clash onto `UBYTE` and `UWORD`, and it would silently
make `WORD` unsigned in the portable build while `src/` is checked
signed. `WORD` is a signed coordinate, so that difference is live.

Never pass `-D` for any of these on the command line: it would rename
symbols inside `src/` too.

## Step 2 harness

`compat/portable/display_test.c` is the step 2 done-criteria check, not
part of the port. It opens one screen and window, draws an X with
`WritePixel`, presents, and exits on Escape or the close button.

    gcc -mwindows -Icompat -Icompat/fakeos \
        compat/portable/display_test.c compat/portable/display.c \
        compat/portable/gfx.c compat/portable/mem.c \
        -lgdi32 -luser32 -o build/display_test.exe

`compat/portable/gfx_test.c` is the S2 check: all 16 columns of a
group, `BltTemplate` set/clear, `BltBitMap` row order.

    gcc -Wall -Wextra -Icompat -Icompat/fakeos \
        compat/portable/gfx_test.c compat/portable/gfx.c \
        compat/portable/mem.c -o build/gfx_test.exe

Expected display test result: black background, solid white border, a
continuous white X corner to corner, a white 8x8 block at the bottom
left. Escape or the close button quits. Verified on the host.

`build/display_dump.exe` adds a text picture of the plane plus probe
lines that sample the diagonals at their true positions. The 80x50 grid
steps every 8th pixel and so steps over the anti-diagonal at
`x = 639 - y`; the probe lines are the ones to read.

    gcc -Wall -Wextra -DDISPLAY_TEST_TRACE -DDISPLAY_TEST_DUMP \
        -mwindows -Icompat -Icompat/fakeos \
        compat/portable/display_test.c compat/portable/display.c \
        compat/portable/gfx.c compat/portable/mem.c \
        -lgdi32 -luser32 -o build/display_dump.exe
