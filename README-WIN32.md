# DeluxePaint I — Win32/GDI port (work in progress)

Source: <https://github.com/clach04/DeluxePaint>. Pre-built
64-bit Windows binaries are published there (Releases) — no build
needed to try it.

A Windows port of the original 1986 DeluxePaint Amiga source
(`src/`, Electronic Arts). The original program logic is unchanged:
all platform work lives in `compat/portable/` (Win32 implementations
of the Amiga APIs `src/` calls), and `src/` carries only flagged
`#ifdef PORTABLE_HOST` seams where the host genuinely differs.
The Amiga build (`Makefile`, vbcc) is unaffected.

This is an early, minimal-invasive port. It starts, draws, paints,
and round-trips picture files. Much remains unimplemented or rough
(see "Known gaps").

## Build

Requires gcc (the portable tree already used for day-to-day host work), known
to build with Strawberry Perl's MinGW-w64 :

    set PATH=C:\compilers\strawberry-perl-5.38.2.2-64bit-portable\c\bin;%PATH%
    sh tools/build-host.sh

Output: `build\dpaint.exe`. Run it with no arguments for the
default 320x200 lo-res screen, or (win32 specific) pass a picture file to load one
at startup, e.g.:

    build\dpaint.exe KingTut.ilbm

Original format arguments are supported; `l` / `m` / `h` select lo-res / med-res / hi-res (`h` = 640x400), as in the original.

Tests (unit harnesses built by the same script):

    sh tools/build-host.sh --test
    ./tools/hostcheck.sh        # every src/ file must still compile

## Running

- **Press F9 right after starting**: it toggles the title strip off
  (dismisses the startup splash/title) and forces a full repaint.
  Press F9 again to bring the title strip back; it is also the fix
  if the display ever looks corrupted. (Keys work only when the
  pointer is not in the control panel or title strip.)
- The window is borderless sort-of-like the Amiga screen. Drag it by the
  blank white area of the menu bar (right of the last menu text),
  or with Alt+Space then Move.
- Menus work by mouse and keyboard (Alt+P = Picture, arrows,
  Enter). Quit is Picture then Quit, Alt+F4, or the close box.
- Window X / Alt+F4 quit immediately. The original does not prompt
  for unsaved changes — work like the 1986 original: save first.
  (A prompt is filed as future work, see below.)

## File formats

| Format | Load | Save | Notes |
|---|---|---|---|
| IFF ILBM (`.ilbm`, `.iff`, `.pic`) | yes | yes | Native format. Exact screen size only (320x200 default). |
| BMP (`.bmp`) | yes | yes | Built-in codec, no libraries. **Uncompressed** BI_RGB only: reads 1/4/8 bpp indexed and 24 bpp true-colour; writes 8 bpp indexed. >32 colours quantize. Exact screen size only. |
| PNG (`.png`) | partial | yes | Built-in codec, no libraries. Reads **indexed (colour type 3) only**, 1/2/4/8 bpp, non-interlaced; writes 8 bpp indexed with stored (uncompressed) DEFLATE blocks, so files are larger than compressed PNGs. Exact screen size only. Truecolour/grayscale/interlaced loads are filed follow-up work. |
| TIFF | no | no | Filed future work (undecided vs PNG). |

Load/Save/Save As go through the native Win32 file dialog;
extension (`*.ilbm`, `*.iff`, `*.pic`, `*.bmp`, `*.png`) selects the codec.
The internal image is Amiga bitplanes with at most 32 colours
(RGB12), so any picture is limited to that palette whatever the
source format.

## What works today

- Startup, window presentation, control panel, menus (mouse +
  keyboard), tool selection.
- Basic drawing tools (pen/line, rect, circle, fill, undo, clear),
  colour picking, magnify window.
- Picture Load / Save / Save As for ILBM, BMP and PNG (round-trip
  verified for BMP/PNG).
- Fill, crosshair feedback, window dragging.

## Known gaps

- Fill after drawing can still corrupt the tool panel
  (`hash:a5d1e0c4`, manual-path dependent; synthetic probes pass).
- Submenu choices (Brush then Size/Flip/..., Color Control, Spare)
  are flattened to top-level items; the sub-choice is not
  reachable.
- The original Intuition file requester (`src/fnreq.c`) is not
  drawn; the Win32 picker stands in (tracked as `hash:e509928c`).
- Palette cycling (colour animation), printer, Workbench icons,
  overlays and beam sync are v1 cuts: present as no-ops/failures,
  never crashes.
- Brush/image transforms, symmetry requester and palette
  requester UIs are stubs or partial.
- Visual placement (panel offset, strip text) awaits comparison
  against Amiga screenshots.
- Fonts are the built-in 8x8 bitmap; user/provided faces are
  future work (`hash:8af3dc4a`).

## Where things stand / what's next

Open work is tracked in `todo.txt` (priority order) with details
under `.issues/<hash>/`. The long-term plan, hard rules (dual
host/Amiga builds, minimal `src/` seams), audit and checklists are
in:

- `docs/audit/PLAN.md` — the port plan (steps 1-9 done)
- `docs/audit/NEXT-SESSION.md` — visual-correctness round
- `docs/checklists.md` — manual + automated test status
- `CONTEXT.md` — glossary

Intermittent issues under watch (possibly fixed now, not seen recently): real-mouse crash (`hash:4da81ccf`), single-axis drawing lock (`hash:4ad4fc38`).
