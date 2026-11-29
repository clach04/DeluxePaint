# Portable v1 plan: Windows/SDL, src/ untouched

Goal: run DeluxePaint on Windows (SDL2 as the first target) without
editing anything under `src/`. Features may be cut in v1; the code may
not be.

## The constraint

`src/` is 78 files of K&R C that includes `system.h`, which includes
the Amiga NDK. Every OS touchpoint is a direct call or a direct struct
field access. "Leave the code alone" therefore means the substitution
happens in two places only:

1. `compat/fakeos/` - headers that stand in for the NDK.
2. A new `compat/portable/` - the implementations those headers declare.

Nothing else changes. `src/` keeps including `<graphics/gfx.h>`; that
file now lives in `compat/fakeos/` and declares the portable API with
Amiga names and Amiga struct shapes.

Consequence: the portable layer must be shaped like Amiga, not like
SDL. `struct RastPort` stays a struct with `BitMap*`, `FgPen`, `DrawMode`
and a `minterms` pointer; SDL blits happen inside `BltBitMap`,
`WritePixel`, `Text`, `RectFill`.

## Capability seams

Six, in dependency order. Each is a set of header declarations plus one
`.c` file.

| Seam | Headers | Calls to implement | v1 scope |
|---|---|---|---|
| S1 memory | `exec/memory.h` | `AllocMem` `FreeMem` `AvailMem` `CopyMem` | full |
| S2 bitmap + blit | `graphics/gfx.h` `rastport.h` `clip.h` `regions.h` `gfxmacros.h` `layers.h` | `InitBitMap` `InitRastPort` `BltBitMap` `BltTemplate` `BltClear` `SetRast` `SetAPen` `SetBPen` `SetDrMd` `SetAfPt` `SetOPen` `WritePixel` `ReadPixel` `Move` `Text` `TextLength` `RectFill` `Draw` `DrawImage` `AreaMove` `AreaDraw` `AreaEnd` `InitArea` `Flood` `WaitBlit` `OwnBlitter` `DisownBlitter` | full minus `Flood` |
| S3 display | `graphics/view.h` `display.h` `copper.h` `gfxbase.h` `sprite.h` `collide.h` `intuition/intuition.h` | `OpenScreen` `CloseScreen` `OpenWindow` `CloseWindow` `MoveWindow` `SizeWindow` `ShowTitle` `SetMenuStrip` `ClearMenuStrip` `OnMenu` `OffMenu` `SetPointer` `ClearPointer` `AutoRequest` `Request` `InitRequester` `ModifyIDCMP` `PutDiskObject` `GetPrefs` | window + menus; no requester |
| S4 input | `devices/inputevent.h` `keymap.h` `intuition/intuition.h` `hardware/cia.h` `custom.h` | `MouseBut` (raw CIA read), `GetMsg` `ReplyMsg` `Wait` `FindPort` `AddPort` `RemPort` | keyboard + mouse, no raw CIA |
| S5 dos | `libraries/dos.h` `dosextens.h` `diskfont.h` `workbench/startup.h` | `Open` `Read` `Write` `Seek` `Lock` `UnLock` `Examine` `ExNext` `IoErr` `DeleteFile` `Rename` `CurrentDir` `DateStamp` `OpenDiskFont` `CloseFont` `AvailFonts` `RemFont` `OpenWorkBench` `CloseWorkBench` | full, fonts from SDL_ttf |
| S6 exec + devices | `exec/*` `devices/timer.h` `printer.h` | `CreatePort` `DeletePort` `FindTask` `Forbid` `Permit` `AddIntServer` `RemIntServer` `OpenDevice` `CloseDevice` `DoIO` `SendIO` | timer yes, printer no |

## v1 cuts

Each cut removes a feature, not a file. The file still compiles; the
entry point returns failure.

- **Palette cycling / colour animation** - `ccycle.c` needs a CIA
  interrupt server. `StartVBlank` returns FALSE, `TogColCyc` is a no-op.
- **Printer** - `print.c` `OpenDevice("printer.device")` fails, `PrintPic`
  shows an error. SDL2 has no printer path.
- **Workbench icons** - `makeicon.c` `PutDiskObject` returns FALSE.
- **Overlays** - `InitOVS`/`SetOverlay` stay no-ops (already are).
- **Raw bitmap I/O menu** - `OpenRaw` `SaveRaw` `SaveRawAs` are already
  undefined; leave them undefined and the menu entry stays `#ifdef doraw`.
- **Beam sync** - `WaitBeam`/`VBeamPos` already disabled at `bmob.c:391`.
- **Font requester, symmetry requester, file requester** - the three
  `symreq.c`/`fnreq.c` requesters need `GadTools`-era Intuition. v1 maps
  them to a single SDL message box or drops the feature.

## Known source defects the port must absorb

These are not stub artifacts; gcc and vbcc both reject them, and Lattice
only accepted them because it was lax. The portable headers must be
shaped to keep the sources compiling unchanged, which means the headers
carry the workaround.

| Defect | Site | Workaround in the header |
|---|---|---|
| `IntuiText` positional initializer has 8 elements, font is 6th | `menu.c:40`, `palette.c:286`, `symreq.c:43` | field order fixed to match, no `Height` |
| `&_TestFont` (a `TextAttr*`) in a static initializer | `palette.c:287` | C forbids; needs a source fix or a non-static `gText` |
| `PackRow` declared `int()`, defined `LONG` | `compat/iff/packer.h:30` | header must declare `LONG` |
| `exit()` called with no args | `dpinit.c:76,99` | K&R declaration |
| `mDispOB` `obmv` used with no prototype | `airbrush.c`, `stretch.c` | `host-decls.h` |
| `MAXBODY` never defined | `palette.c:149-152` | `0xffff` per `palette.c:890` |
| `IntuitionBase` is `long` passed to `CloseLibrary` | `dpinit.c:98` | header takes `long` |
| `__chip` (48 sites) | 9 files | `#define __chip` |

## Order of work

1. S1 + S2, host only: replace `compat/fakeos` structs with real
   layouts backed by plain malloc, prove `BltBitMap` into an in-memory
   surface.
2. S3 + S4 on SDL2: one window, one surface, keyboard/mouse into
   `IntuiMessage`.
3. S5 dos + fonts.
4. S6 timer.
5. Only then decide which cuts are permanent.

## Open questions

- SDL2 or SDL3? SDL3 is current; SDL2 has the larger sample base.
- Single window at 640x400 letterboxed, or a resizable window with a
  scaled surface? The code assumes fixed VDC 640x400 and reads
  `screenBox` once.
- Palette: 32-colour `ColorMap` as an SDL palette, or a 16-bit
  surface with a lookup table? `palette.c` writes `SetRGB4` per entry.

## Progress

- S1 memory: `compat/portable/mem.h` `mem.c`. Done.
- S2 gfx: `compat/portable/gfx.h` `gfx.c`. Done, with the v1 cuts
  noted in `compat/portable/README.md`.
- Host syntax check: `./tools/hostcheck.sh` (or `make hostcheck`),
  76 of 78 files clean. The two failures are the source defects above.

`compat/fakeos/` currently holds stub headers, not the portable ones.
The switch happens when S3 lands: `amiga-stubs.h` starts including
`portable/*.h` instead of declaring the types itself.
