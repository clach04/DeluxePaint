# Next session: visual correctness round 2 (panel placement, tools, palette)

Read `docs/audit/PLAN.md` first, then `CONTEXT.md`, then this file.
Debug/test techniques are in `AGENTS.md` (probes, gdb, menu-state and
pixel captures). Baseline commands are at the bottom.

## State

HEAD `27e19fb`. Tree clean (probes live in `build/`, gitignored).
Steps 1-8 done. Step 9 task 1 done (`9d47bf8`): all 26 menu items
fail cleanly (no crash/hang), ESC dismissable. Since then:

- `560ef6c` OnMenu/OffMenu decoding fix (Picture menu greyed at startup).
- `9d848ad` Text rasteriser (GDI mask path) — superseded at YSize 8 by:
- `39819d6` Built-in original 8x8 bitmap font at YSize 8 (topaz metrics:
  advance 8, height 8, baseline 7). Hello World PNG proves it (`build/hello_world.png`, regenerate with `build/hello.c`).
- `eeaa80a` Pen semantics (WritePixel/RectFill honour FgPen per plane)
  + real BltBitMap minterms (A=C=dest, B=source; plane mask).
- `4e1b20e` Byte-swap `__chip` data at build time (`tools/byteswap-chip.pl`,
  generated copies in `build/gen/`). Icons/pen-strip were garbled by
  little-endian storage of big-endian word data read bytewise.
- `27e19fb` Presentation: DIB rows flipped (whole screen was vertically
  mirrored) + picture presents below the Win32 menu bar (window grown
  by menu height; mouse y subtracts it). Client == plane size exactly.

Verified anchors: `sh tools/build-host.sh --test` (blitter, pool,
dupfree, font, gfx all ALL OK); `hostcheck` exactly 1 failure
(`packerf.c PackRow`, known); drag probe CHANGED-YES; UNDO/CLR cells
match templates 121/121 upright in plane AND screenshot.

Formats: default LORES 320x200 (src fmt 0, xShft=yShft=1 over a
640x400 authoring space). `dpaint.exe h` = 640x400 (fmt 2), works.
User decision: stay authentic LORES default for now; `h` later.

## Open issues (user-reported, this round)

1. **Panel still looks too low.** Plane-correct (pen strip at plane
   y=11+), but presentation offset puts it 20px below window top and
   src reserves `curMBarH=11` plane rows for its own strip. Compare
   against Amiga screenshot; decide if offset/presentation needs
   rework (e.g. present plane row 0 at client 0 and let Win32 menu
   overlay, accepting top clipping — or keep offset). VERIFY with
   fresh screenshots before changing.
2. **Stray "Color" text near top.** = `DispPntMode` (dispnum.c:85)
   drawing the paint-mode name into the strip area (plane y<11) when
   titleShowing. Authentic src drawing; looks odd below the Win32 menu.
   Decide: keep (authentic), suppress under PORTABLE_HOST, or move.
3. **Colour palette picker looks off.** Colour pane is drawn on a
   1-plane display (colours collapse) — partly expected v1. Check
   geometry vs Amiga screenshot before judging.
4. **Tools don't respond (CLR does nothing).** Suspects: (a) mouse
   coord mapping after presentation offset (WndProc subtracts menuH;
   posted-click probe at panel cells needed), (b) `mClearToBg` fill
   pen (cpbgcol plane-0 bit may already match screen → no visible
   change), (c) BUP/BDOWN pane routing. Test with posted clicks on
   UNDO/CLR/pencil cells in both formats, plane-dump before/after.
5. **CopyWNotice double-strike emboss** (pen0 at +6/+30, pen1 at +5/+29,
   prism.c:256): authentic src, looks smeared at 8px. TODO revisit
   later; do not "fix" without user go-ahead.

## Queued features (after the above)

- Fill pattern in RectFill (AreaPtrn; magnify divider checkpat is the
  visible case). Note `curFilPat` has NO callers in this drop.
- DrawImage (dispnum arrows, palette icons; palbms data already
  byte-swapped by the build transform).
- User-provided/real fonts: issue hash:8af3dc4a.

## Baseline (paste output before changing anything)

    export PATH="/c/compilers/strawberry-perl-5.38.2.2-64bit-portable/c/bin:$PATH"
    sh tools/build-host.sh --test
    ./build/blitter_test.exe && ./build/pool_test.exe && ./build/font_test.exe && ./build/gfx_test.exe
    ./tools/hostcheck.sh          # expect exactly the 1 PackRow failure
    git status --short -- src/    # expect clean

Probes in build/ (regenerate links from /tmp/build-host-objs.txt):
probe.c (menu ids), menuprobe.c (menu states), inprobe.c (plane dumps),
panelprobe.c/paneldump.c, noticepng.c (screenshots), cmpcell.c
(screenshot-vs-template match), dragprobe.c, hello.c (font proof).
