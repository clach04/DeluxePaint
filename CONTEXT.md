# CONTEXT

Glossary for the DeluxePaint Amiga source drop and its portable port.
Glossary only: no implementation detail, no spec.

## Platform

**Amiga** - the original target: m68k, Kickstart 1.x, Motorola 68000.
The build target in `Makefile` (`+kick13`) is the authority.

**NDK** - Amiga Native Development Kit 3.2. Header and `amiga.lib`
source of truth for every OS call.

**vbcc** - the cross compiler used now. Replaces the original Lattice C
plus BLink overlay linker.

**Kickstart 1.x** - the ROM the binary assumes. Anything OS 2.0+ is out
of scope.

**Amiberry** - the emulator used to run the result (A500, 1.3 ROM).

## Build

**overlay** - a demand-loaded code segment in the original BLink build.
The vbcc port links flat, so overlays are inert.

**stub** - a function that exists only to satisfy the linker. Present
here for Lattice runtime calls and overlay hooks.

**shim** - a portable replacement for one Amiga API, backed by the
portable layer.

**gap class** - one of A through F in
`docs/audit/amiga-api-gaps.md`. The classification of a missing API.

## Source drop

**source drop** - the 1986 release as published: `src/`, `compat/`,
`tools/`, PDFs, `License`. Missing modules referenced by
`src/prism.txt` are part of the drop, not gaps I introduced.

**prism.txt** - the original overlay and library link line. The
checklist for what the drop expects to exist.

**lattice.c** - `compat/lattice.c`, the shim file for Lattice runtime
calls the drop does not include.

## Runtime concepts

**IMode** - a paint mode: draw, fill, text, brush, symmetry. The table
`imodes[]` is the dispatch; the `*Mode` externs are dead PC-era names.

**BMOB** - a bitmap object: a picture plus its mask, position, and
cookie state. The unit brushes and objects are made of.

**Pane** - a sub-window of the DPaint screen with its own handler. The
UI is a tree of panes.

**VDC** - virtual device coordinates, 640x400. All drawing is mapped
from VDC to screen pixels.

**Zoom factor** - integer multiplier enlarging the whole presented
window image; each native pixel becomes a solid block of that size.
Zoom is display-only: it does not change the native resolution
(`l/m/h` bitmap size) and adds no detail. Distinct from the
magnify tool, which enlarges part of the picture inside DPaint.

**DPHook** - the shared-bitmap hook that lets an external program draw
into DPaint's screen. Version 1 in this drop.

## Audit terms

**portable layer** - the future API surface that replaces direct Amiga
calls. Not yet designed; the audit only names the gaps.

**dead reference** - a symbol with no definition and no live caller.
Delete, do not shim.