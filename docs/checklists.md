# Test checklists

Two lists. **Manual (user)** is what only a human at the real window can
judge: feel, drag tracking, crosshair artifacts, colors beyond plane 0.
**Automated (agent/probe)** runs headless via `build/probe_click.c`
(test-only, gitignored, constructor thread; `DP_PROBE=<mode>` env var,
one mode per run — a hang or crash kills the run, which is itself a
result). Client coords == plane coords 1:1 at 320x200 LORES.

## Manual (user)

Startup: window opens non-black, panel icons legible, copyright notice
dismisses on click/key.

- [ ] Startup: icons + panel visible without touching mouse
- [ ] F9 toggles title bar without hanging (window stays responsive)
- [ ] Quit works (Alt+F4 / close box / menu Quit)
- [ ] Button press: icon inverts on DOWN, restores exactly on UP
- [ ] Free draw: drag draws a continuous line in current pen color
- [ ] Dotted/free line variants draw as before

TBD

- [ ] Filled square (button 6, right side of cell): rubber-band rect
      during drag, solid filled rect remains on release
- [ ] Outline square (button 6, left side): frame only, remains on release
- [ ] Crosshair lines: note any artifacts left behind after a drag

## Automated (agent)

Results below measured 2026-12-13 on HEAD `8ca5b3c` (post
Perl-removal). Re-run and update values when behaviour changes;
a mode that hangs/crashes is a FAIL, not a skip.

Unit suites (built by `tools/build-host.sh --test`, run directly):

- [x] `build/gfx_test.exe` — columns, template, blitter minterms,
      pen semantics, RectFill minterm/pattern truth tables (PASS)
- [x] `build/blitter_test.exe` — all 256 minterms, COPYA, BSH (PASS)
- [x] `build/font_test.exe`, `build/pool_test.exe`,
      `build/dupfree_test.exe` (PASS)
- [x] `build/input_test.exe` — port round-trip, Wait pump,
      MouseBut (PASS; revived 2026-12-13, was unlinkable stale)

Probe modes (`gcc -mwindows -O1 -o build/probe_click.exe
@/tmp/build-host-objs.txt build/probe_click.c -lgdi32 -luser32`, then
`DP_PROBE=<mode> ./build/probe_click.exe`, one mode per run):

- [x] `SCAN` — panel white-count grid (geometry sanity) (PASS)
- [x] `THUMB` — full-client 4px-block thumbnail (canvas/panel
      placement) (PASS, 320x200)
- [x] `CLICK:313,134` — CLR button: DOWN inverts, UP restores
      (measured cell white 405 -> 356 -> 405; CLR subcell 85px)
- [x] `DIV` — magnify divider checkerboard after button 14 +
      canvas click (PASS, divider rendered)
- [~] `FRECT` — right-click button 6 bottom-right (IM_frect):
      feedback fills during drag, final fill on release.
      Measured blank=72-250, drag grows, release holds fill -
      behaviour PASS, but printed expectations (0/<41>/<2221>)
      are stale (assume blank canvas; probe now starts over
      non-blank init). Update probe expectations, not app.
- [x] `DRAW` — free-draw drag increases ink in the drag region
      (blank=0, dragged=82-91)
- [x] `BURST` — 60-move fast drag: region changes, window
      responsive (before=983 after=1203 alive=1)
- [x] `FLOOD` — 800 rapid moves, then CLR click still restores
      (85px before/after, alive=1 hung=0)
- [x] `EARLY` — drag the instant the window appears (pre-settle)
      (after-early=984, after-late=1051, alive=1 hung=0)
- [~] `SMOKE` — DRAW + FRECT in one launch (DRAW PASS;
      `pick_dark_pen` still reports "none worked" - palette
      swatch coords unmapped, see blind spots)
- [x] `STRESS` — out-of-bounds drags, focus-loss mid-drag,
      rapid tool switching, right-drag spam (PASS 2/2, region
      983->1898, alive=1 hung=0; crash watch hash:4da81ccf)

ILBM round-trip (`build/rt_probe.c`, `DP_PROBE=RT`, checker
`build/ilbmcheck.pl`): load KingTut copy -> Picture>Save ->
reload -> re-save. PASS (pixels diff 0/64000, CMAP equal).

Fill (`build/fill_probe.c`, `DP_PROBE=FILL`): outline rect ->
panel button 4 (IM_fill) -> interior seed click. PASS 3/3
standalone (interior 0->5151, exterior unchanged). Was segfault:
`WrdAddr` cast heap ptr through 32-bit ULONG on Win64 (gdb heap
<4GB masked it). Boundary-mode `Flood()` still stub - see
hash:77340fa4 (no caller today).

Intermittence watch (updated 2026-12-13): axis-lock root cause
found and fixed (`f78e6a4` SHORT externs, now `typedef short
BOOL` site 3). User reports X/Y lock not reproducible since;
explicit Shift-release / Alt-then-Shift retests still pending
(hash:4ad4fc38). Probe loops remain deterministic-clean with
synthetic input (THUMB/BURST/EARLY/FLOOD/SMOKE above). If it
wedges manually: tap Shift once (revives if modifier stuck),
note whether moving the mouse (no buttons) ever unwedges it,
and whether the line is at the last drag x/y. `DPTRACE` env
(blitter.c) plus a debugger attach would name the stuck stack.

Known blind spots (probe cannot judge yet):

- Canvas starts plane-0 white at LORES without a picture arg;
  white pen on white canvas is invisible to the probe.
  Contrast-dependent checks need a dark pen picked first
  (`pick_dark_pen` in probe; palette coords still unmapped -
  SMOKE logs "PICK none worked", DRAW still passes via default
  pen behaviour).
- Colour WAS plane-0-only pre-`22c1b1f`; now PresentWindow
  expands all planes via palette (verified: KingTut.ilbm shows
  30 distinct colours, `build/colscan.c`). Probe white-count
  modes above still only judge plane-0 luminance - colour
  fidelity itself needs the manual check or colscan.

Probe edit rule: trace experiments (e.g. RectFill env trace) go in,
run, and come back out before commit. Never commit a trace.
