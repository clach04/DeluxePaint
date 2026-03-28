# CLAUDE.md — DeluxePaint (1986 Amiga Source)

## Project Overview

This is the original 1986 source code for **DeluxePaint** (internally codenamed **PRISM**), a landmark digital painting application developed by Electronic Arts for the Commodore Amiga. The source was released by the Computer History Museum for educational and preservation purposes under a special 75-year license (see `License`).

The codebase is a historical artifact. It targets **Amiga OS** running on a **Motorola 68000** processor and uses Amiga-specific hardware, OS APIs, and build tooling that do not exist on modern systems.

---

## License

Computer History Museum license — non-commercial, non-transferable, single-user only. Do not distribute modified versions or make functionality available to multiple users. See `License` for full terms.

---

## Repository Layout

```
DeluxePaint/
├── License                        # Computer History Museum 75-year license
├── README.md
├── DeluxePaint_I_manual.pdf       # Original DPaint 1 user manual (36 pages)
├── DeluxePaint_I_refcard.pdf      # Reference card (6 pages)
└── src/                           # All source code (89 files)
    ├── *.C  (77 files)            # C translation units — ALL UPPERCASE filenames
    ├── *.H  (11 files)            # Headers — ALL UPPERCASE filenames
    └── PRISM.txt                  # Amiga linker/overlay build script
```

---

## Build System

**This code cannot be built with modern tools without substantial porting work.**

`src/PRISM.txt` is an **Amiga linker configuration file** — not a Makefile or CMake script. It defines:

- **ROOT segment**: modules always resident in memory (listed first)
- **OVERLAY segment**: modules loaded on demand; not all code is in memory simultaneously
- **LIBRARY**: links against `amiga.lib`, `lc.lib`, `debug.lib`
- **TO**: output executable named `prism`

The Amiga C compiler was used (not GCC/Clang). Header paths use backslash separators (`<exec\types.h>`, `<librarie\dosexten.h>`) which are Amiga-specific.

`PRISM.C` contains `OVSInfo` which configures overlay callbacks (`OvsPrepare`/`OvsEnd`) and a panic handler. The overlay manager intercepts `InitOVS()` in `INITOVS.C`.

---

## Language and Code Style

**C dialect: K&R (pre-ANSI C)**

### File Naming

All source and header filenames are **ALL UPPERCASE**: `PRISM.C`, `PALETTE.C`, `BLITOPS.C`, `PRISM.H`.

### Module-Local Functions

```c
#define local static
```

This appears at the top of most `.C` files (also in `GRDEFS.H`). `local` is **not a language keyword** — it is a project convention marking translation-unit-private functions. Treat it as a visibility annotation equivalent to `static`.

### Function Naming

camelCase with an uppercase first letter for exported symbols:
`mainRefresh()`, `FreeUpMem()`, `PaneRefrAll()`, `OvsPrepare()`, `ChipAlloc()`.

### Constants and Macros

ALL_CAPS: `REPOP`, `XOROP`, `ANDOP`, `COOKIEOP`, `YES`, `NO`, `FAIL`, `SUCCESS`, `BLTADDR`.

### K&R Parameter Style

```c
UBYTE *DAlloc(size, flags)
LONG size;
USHORT flags;
{ ... }
```

Parameters are declared after the argument list, not inside it. This is valid K&R C but differs from ANSI C. Do not "fix" this unless performing a deliberate modernization port.

### No Header Guards

Most headers lack `#ifndef` include guards — correct for 1986. `DPIFF.H` is a rare exception. Do not add guards speculatively; they were not part of the original design and may change include-order semantics.

### Global Variables

Many globals are declared at file scope and referenced elsewhere via `extern`. There is no central globals header; each `.C` file declares its own `extern` references at the top.

### Debug Conventions

```c
#define dprintf   if (haveWBench) printf   /* gates output on Workbench availability */
#ifdef DebUG                               /* note mixed case — DebUG, not DEBUG */
...
#endif
```

`/* #define THEIRWAY */` in `PRISM.H` is a commented-out conditional compilation flag affecting `prism`, `pgraph`, and `mainmag`. Do not enable without understanding all affected code paths.

### Coordinate System Macros

```c
#define PMapX(x)  ( (x) >> xShft )   /* virtual -> physical coordinate */
#define VMapX(x)  ( (x) << xShft )   /* physical -> virtual coordinate */
```

`xShft`/`yShft` are global shift values encoding the current screen format. All coordinate mapping goes through these macros.

---

## Core Data Structures

Defined primarily in `src/PRISM.H` and `src/GRDEFS.H`:

| Type | Description |
|------|-------------|
| `Point` | `SHORT x, y` — 2D point |
| `Dims` | `SHORT w, h` — width/height |
| `Box` | `SHORT x, y, w, h` — rectangle |
| `BoxBM` | `Box` + `struct BitMap *` — bitmap with bounds |
| `BMOB` | Masked Bitmap Object — the brush/cursor primitive |
| `Pane` | Sub-window with char/mouse/paint procedure pointers |
| `Range` | Color cycle range (palette animation) |
| `BlitterRegs` | Memory-mapped struct over Amiga blitter at `0xDFF040` |
| `DPHook` | Inter-process bitmap sharing interface |
| `OVSInfo` | Overlay system configuration |

`GRDEFS.H` contains an older, partially overlapping set of graphics definitions reflecting pre-Amiga conventions. Both headers may be included in the same module.

---

## Paint Modes

Defined in `src/PRISM.H` as integer constants (not a C enum):

```c
#define NPaintModes 8

#define Mask        0
#define Color       1
#define Replace     2
#define Smear       3
#define Shade       4
#define Blend       5
#define CyclePaint  6   /* same as Color but cycles colors */
#define Xor         7
```

The source comment is explicit:
> *changing this enumerated type requires changes to arrays in menu, pgraph, dispnum, bmob*

Any addition, removal, or reordering of paint modes requires parallel updates in:
- `src/MENU.C`
- `src/PGRAPH.C`
- `src/DISPNUM.C`
- `src/BMOB.C`

---

## Module Architecture

| Area | Files |
|------|-------|
| Main + Init | `PRISM.C`, `DPINIT.C`, `DPINIT2.C`, `FONTINIT.C`, `INITOVS.C` |
| Paint Window | `PAINTW.C`, `PANE.C`, `CHPROC.C` |
| Palette | `PALETTE.C`, `PALBMS.C`, `DOPALETT.C`, `CCYCLE.C`, `HSV.C` |
| Drawing Primitives | `BOX.C`, `CONIC.C`, `POLYF.C`, `POLYH.C`, `GEOM.C` |
| Transformations | `ROTATE.C`, `STRETCH.C`, `SHEAR.C`, `BEND.C`, `BRXFORM.C`, `ROT90.C` |
| Graphics Ops | `BLITOPS.C`, `MASKBLIT.C`, `BITMAPS.C`, `BMOB.C` |
| Color Modes | `MODES.C`, `BLEND.C`, `SHADE.C`, `REMAP.C` |
| Tools | `CURBRUSH.C`, `FILL.C`, `AIRBRUSH.C`, `CLIP.C`, `TEXT.C` |
| File I/O | `DPIO.C`, `FNREQ.C`, `DPIFF.C`, `IFFR.C`, `IFFW.C`, `ILBMR.C`, `ILBMW.C` |
| Menus + UI | `MENU.C`, `MAGWIN.C`, `SYMREQ.C`, `DOSYMREQ.C` |
| Input | `CTRPAN.C`, `KEYJUNK.C`, `MOUSEBUT.C`, `TIMER.C` |
| Magnify View | `MAINMAG.C`, `MAGOPS.C`, `MAGWIN.C`, `MAGBITS.C` |
| Memory + Util | `DALLOC.C`, `CURSOR.C`, `MESSAGE.C`, `RANDOM.C`, `DISTANCE.C`, `DISPNUM.C` |

**ROOT vs OVERLAY**: Modules in the ROOT segment (`PRISM.C`, `MENU.C`, `BLITOPS.C`, `PANE.C`, etc.) are always in memory. Overlay modules (`PALETTE.C`, `FILL.C`, `ROTATE.C`, `DPIO.C`, IFF I/O, etc.) are loaded on demand. Cross-calls between two overlay modules are unsafe without going through the overlay manager.

---

## Amiga Hardware and OS Dependencies

- **Blitter chip**: Direct register access via a struct mapped to `0xDFF040`. Blitter minterms are defined in `PRISM.H`: `REPOP` (0xCC), `XOROP` (0x66), `ANDOP` (0x88), `COOKIEOP` (0xCA), etc.
- **Amiga OS APIs**: `AllocMem`/`FreeMem` (not `malloc`/`free`); `struct BitMap`, `struct RastPort`, `struct Window`, `struct Screen`, `struct ViewPort`, `struct Menu` are all Amiga Intuition/Graphics library types.
- **Memory flags**: `MEMF_PUBLIC` for general memory; `MEMF_CHIP` required for any data accessed by blitter DMA.
- **Custom allocator**: `DALLOC.C` provides `DAlloc()`/`DFree()`/`ChipAlloc()` wrappers that prepend allocation size to each block. These are the project's standard heap interface — do not replace with `malloc`/`free`.
- **IFF/ILBM format**: The file I/O stack (`DPIFF.C`, `IFFR.C`, `IFFW.C`, `ILBMR.C`, `ILBMW.C`) implements the Amiga Interchange File Format. This is a custom implementation critical for brush and picture file compatibility. Do not refactor it casually.
- **DPHook** (`DPHOOK.H`): Inter-process bitmap sharing mechanism allowing other Amiga applications to access DPaint's screen bitmap.

---

## Key Files Reference

| File | Purpose |
|------|---------|
| `src/PRISM.C` | `main()` entry point; global variables; overlay callbacks |
| `src/PRISM.H` | Core definitions: paint modes, key codes, blitter ops, major typedefs, utility macros |
| `src/GRDEFS.H` | Older graphics definitions; some overlap with `PRISM.H` |
| `src/SYSTEM.H` | Amiga OS include aggregator (Exec, Graphics, Intuition, Devices) |
| `src/PALETTE.C` | Palette management — largest file (~1336 lines) |
| `src/BLITOPS.C` | Amiga blitter hardware operations |
| `src/DALLOC.C` | Custom memory allocator wrapping `AllocMem`/`FreeMem` |
| `src/DPIFF.C` | DPaint IFF file read/write for brush and picture files |
| `src/PRISM.txt` | Amiga linker script — ROOT/OVERLAY segments and library dependencies |
| `DeluxePaint_I_manual.pdf` | Original user manual — authoritative reference for intended behavior |

---

## Guidance for AI Assistants

1. **Not buildable on modern systems.** Amiga OS headers, the Amiga C compiler, and blitter hardware are unavailable on modern platforms. Do not provide `gcc`/`clang` build instructions without acknowledging the porting effort required.

2. **K&R parameter style is intentional.** Old-style parameter declarations are correct for this codebase. Do not convert to ANSI style unless explicitly performing a modernization port.

3. **`local` is not a language keyword.** It expands to `static` via `#define local static`. Treat it as a module-visibility annotation, not a special construct.

4. **PaintMode is an ordered integer sequence, not an enum.** Adding, removing, or reordering modes requires synchronized updates in `MENU.C`, `PGRAPH.C`, `DISPNUM.C`, and `BMOB.C`.

5. **Overlay constraints are real at runtime.** Two overlay-resident modules cannot safely call each other directly. Cross-overlay calls must go through the overlay manager. This is not enforceable at link time.

6. **Memory management is Amiga-specific.** `AllocMem`/`FreeMem` differ from `malloc`/`free` in both API and semantics. Chip memory (`MEMF_CHIP`) is required for blitter DMA-accessible data. Use `DAlloc`/`DFree`/`ChipAlloc` from `DALLOC.C` as the project's heap interface.

7. **IFF file format is load-bearing.** The `DPIFF`/`IFFR`/`IFFW`/`ILBMR`/`ILBMW` stack defines the file format for DPaint brush and picture files. Changes affect file interchange compatibility.

8. **No header guards in most files.** This is historically correct. Do not add them unless working on a deliberate port, and be aware of potential include-order side effects.

9. **The manual is authoritative.** `DeluxePaint_I_manual.pdf` describes the intended user-facing behavior of every tool and mode. Consult it when code intent is unclear.
