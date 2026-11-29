# Amiga API gap audit

Scope: static audit of `src/*.c` + `compat/*.c` against NDK 3.2 and the
vbcc `+kick13` target declared in `Makefile`. No build was run: no vbcc,
vasm, vlink or NDK is installed on this host. Every "missing" below is
therefore a compile/link prediction, not an observed error.

Method: collect every `name(` token in the sources, subtract every name
defined by a function definition, `#define`, or `extern` declaration in
`src/`, `compat/`, and `compat/iff/`. Residue = unresolved. 178 names
remain; 68 are prose words in comments, the rest are classified below.

## Class legend

| Class | Meaning | Portable-layer cost |
|---|---|---|
| A | NDK 3.2 / amiga.lib call with no local definition | thin shim over the portable layer |
| B | Classic-Amiga-only call, no portable equivalent in the original design | new code, design decision needed |
| C | Symbol with no definition and no caller (dead) | delete or ignore |
| D | Missing static/overlay module from the source drop | reimplement or drop the feature |
| E | Compiler/runtime library gap (Lattice -> vbcc) | shim, already partly done in `compat/lattice.c` |
| F | Header or target-configuration gap | build-system fix |

## A. NDK / amiga.lib calls (shim targets)

Graphics and layers: `SetAPen` `SetBPen` `SetDrMd` `SetRast` `SetAfPt`
`SetOPen` `SetFont` `SetPointer` `ClearPointer` `InitRastPort`
`InitBitMap` `Move` `Text` `TextLength` `RectFill` `Draw` `DrawImage`
`AreaMove` `AreaDraw` `AreaEnd` `InitArea` `WritePixel` `ReadPixel`
`BltClear` `BltTemplate` `WaitBlit` `OwnBlitter` `DisownBlitter`
`ClipBlit`.

DOS: `Open` `Read` `Write` `Seek` `Lock` `UnLock` `Examine` `ExNext`
`IoErr` `DeleteFile` `Rename` `CurrentDir` `DateStamp` `Open` `Close`.

Exec: `AllocMem` `FreeMem` `AvailMem` `CopyMem` `CreatePort`
`DeletePort` `FindPort` `FindTask` `Forbid` `Permit` `Wait`
`AddPort` `RemPort` `AddIntServer` `RemIntServer` `OpenLibrary`
`CloseLibrary` `OpenDevice` `CloseDevice` `DoIO` `SendIO`.

Intuition / Workbench: `OpenScreen` `CloseScreen` `OpenWindow`
`CloseWindow` `MoveWindow` `SizeWindow` `ShowTitle` `SetMenuStrip`
`ClearMenuStrip` `OnMenu` `OffMenu` `AutoRequest` `Request`
`InitRequester` `ModifyIDCMP` `OpenWorkBench` `CloseWorkBench`
`PutDiskObject` `GetPrefs`.

Graphics base / misc: `GetRGB4` `SetRGB4` `LoadRGB4` `VBeamPos`
`WaitTOF` `AvailFonts` `CloseFont` `RemFont`.

Note on `TextLength`: NDK 3.2 declares `TextLength(rp, str, len)`, but
six call sites pass `(rp, str, strlen(str))`, so the length argument is
already there. `src/text.c:59` `CLength` is the only wrapper.

## B. Classic-Amiga-only, no portable equivalent

| Symbol | Site | Why it is a design problem |
|---|---|---|
| `Flood` | `src/pgraph.c:311` `PFloodBndry` | `graphics/rastport` flood fill; portable layer needs its own fill |
| `VBeamPos` | `src/bmob.c:103` `WaitBeam` | beam sync; `WaitBeam` is already disabled at `bmob.c:391` |
| `AddIntServer`/`RemIntServer` | `src/ccycle.c:120,123` | palette cycling on a CIA interrupt |
| `MouseBut` (defined) | `src/mousebut.c` | reads `ciaa.ciapra` and `custom.potinp` directly |
| blitter register writes | `src/blitops.c:23` `0xDFF040` | direct `BlitterRegs` access, bypasses `graphics` |
| `PutDiskObject` | `src/makeicon.c:226` | Workbench `.info` project icons |
| `GetPrefs` | `src/fnreq.c:738` | system prefs for the requester font |
| `OpenRaw` `SaveRaw` `SaveRawAs` | `src/menu.c:95-97` | raw IFF/ILBM save menu entries, unimplemented |
| `ClipBlit` | `src/bmob.c:396`, `src/mainmag.c:60` | only under `#ifdef DOLAYERS` (off) and one live call |

## C. Dead references (no definition, no live caller)

`BADDR` (`iffr.c:33`, commented), `GWriteEOF` (`iffw.c:181`,
commented), `MayGetCh` (`keyjunk.c:45`, comment), `FN_Listen`
(`reqcom.c:18`, comment), `NOT` (`bmob.c:81`, comment), `Pallete`
(`chproc.c:143`, comment), `BMLike` `NewShBM` `compcolw`
(`shear.c:100-110`, inside a block marked "not yet converted").

The 16 `*Mode` names (`AFillMode` `BFillMode` `FRectMode` `FCircMode`
`FOvalMode` `ShadMode` `DrawMode` `NullMode` `OvalMode` `ReadMode`
`RectMode` `SelBrush` `TextMode` `VectMode` `BrStretch` `CircMode`
`CurvMode`) are declared `extern` in `src/chproc.c:14-17` and
`src/prism.c:18` but never defined. They are leftovers from the PC
Prism build; the Amiga build dispatches through `imodes[]` in
`src/paintw.c:237`. Delete the externs.

`ITEMNUM` `MENUNUM` `SUBNUM` (`src/menu.c:396-398`) and `BNDRYOFF`
(`src/pgraph.c:281`, `src/prism.c:251`) are used but never defined and
have no NDK equivalent. `BNDRYOFF` is a `graphics` layers call that was
dropped from the source drop; the menu macros are Lattice-era
`intuition` decoding helpers. Both need a local definition to link.

## D. Missing modules from the source drop

`copymem.o` is listed in `src/prism.txt:19` but no `copymem.c` exists.
Verdict: redundant, not a gap. Its only consumers are
`src/packerf.c:29,87`, which call `CopyMem`, an `exec/memory.h` inline
provided by NDK 3.2. The original `copymem.o` was a Lattice-era
duplicate of the OS call. Nothing else references it.

Overlay machinery is gone but still called: `InitOVS`
(`src/initovs.c`, a no-op stub) and `SetOverlay`
(`src/prism.c:224`) expect an overlay manager that the vbcc flat link
does not have. `InitRead`/`InitWrite` (`src/initread.c`,
`src/initwrit.c`) are stubs whose only job was to pull in overlays.
Portable design must decide: keep flat (stubs are correct) or emulate
demand-loading.

`OvsPrepare`/`OvsEnd`/`ovsInfo` (`src/prism.c:36-49`) drive overlay
load/unload hooks around every mode change. With no overlay manager
they are inert but still called; harmless, but they are the seam where
a portable resource loader would attach.

## E. Compiler / runtime gaps (Lattice -> vbcc)

Already shimmed in `compat/lattice.c`: `LFMULT` `movmem` `setmem`
`stcu_d` `stscmp` `DbgLog` `KPrintF` `BootIT`.

Still unshimmed:

- `__chip` (48 sites, 9 files): `actbms.c` 26, `dotbms.c` 6,
  `cursbms.c` 5, `palbms.c` 3, `dispnum.c` 2, `fnbms.c` 2,
  `pgraph.c` 2, `cursor.c` 1, `penmenu.c` 1. Lattice memory-class
  specifier on a bitmap array; no vbcc or gcc equivalent. Hard syntax
  error in any compiler that is not Lattice. Portable fix: drop the
  specifier, or `#define __chip` away in a compat header.
- `printf` (11 files), `sprintf`, `strcpy` `strcat` `strlen`
  `strncpy` `strcmp` `tolower` (11 files), `exit` (3 files). No
  `stdio.h` or `stdlib.h` is reachable: `src/system.h` includes only
  Amiga headers, and the sole `stdio.h` include is in
  `compat/lattice.c`. Under `+kick13` there is no libc, so these are
  implicit-function link errors. Needs a `compat/vbccrt.c` with
  `stdio.h`/`stdlib.h`/`string.h`/`ctype.h` shims over the portable
  layer.
- `dprintf` is `#define dprintf if (haveWBench) printf`
  (`src/prism.h:358`), so every debug call becomes a `printf` call.
- `KPrintF` is `#define KPrintF printf` in `src/bitmaps.c:16` but a
  no-op function in `compat/lattice.c`. Two definitions, one macro:
  the macro wins in `bitmaps.c` only. Pick one.
- `local` is `#define local static` in `src/grdefs.h:17`, but
  `grdefs.h` is included by zero files. `src/paintw.c` and others use
  `local` and rely on `prism.h` or the compiler. Verify before build.

## F. Header / target gaps

- `src/system.h` includes `intuition/intuition.h` but never
  `intuition/intuitionbase.h`; `IntuitionBase` is declared `long` in
  `src/prism.c:71` and passed to `CloseLibrary`, which wants
  `struct Library *`. Type mismatch, not a missing API.
- `src/mousebut.c` includes `hardware/cia.h` and
  `hardware/custom.h` and declares `extern volatile struct Custom
  custom;` - the NDK declares this in `hardware/custom.h` already, so
  the extern is a duplicate with a different type qualifier.
- `src/blitregs.h` hardcodes `0xDFF040` and is included by zero files;
  `src/blitops.c:23` redeclares the same pointer.
- `src/intuall.h`, `src/plbm.h`, `src/packer.h`, `src/grdefs.h` are
  dead headers (zero includers). `compat/iff/packer.h` and
  `compat/iff/ilbm.h` are the live ones.
- `Makefile` uses `+kick13` and `-lamiga`; `src/timer.c` needs
  `devices/timer.h` (present in `system.h`) and `src/print.c` needs
  `devices/printer.h` (included directly). Both fine.
- `src/dpinit.c:28-30` redeclares `OpenWindow`, `Intuition`,
  `OpenScreen` with empty parameter lists; under vbcc this conflicts
  with the NDK prototypes. Remove.

## Suggested order of work

1. Class F build fixes (headers, duplicate externs) - unblocks compile.
2. Class E CRT shim plus `__chip` removal - unblocks compile and link.
3. Class C deletions - removes link noise.
4. Class A shim layer - the portable surface.
5. Class B and D - design decisions, one ADR each.

## Status of the audit

Static only. No compiler was run against the tree: this host has no
vbcc, vasm, vlink, or NDK. A host gcc 13.1.0 (MinGW-W64, from
Strawberry Perl) is present and works, but 70 of 82 files stop at
`fatal error: exec/types.h: No such file or directory`, so a gcc pass
adds nothing until Amiga headers exist. See `docs/audit/host-gcc.md`
for the command to re-run once an NDK or AROS headers are dropped in.