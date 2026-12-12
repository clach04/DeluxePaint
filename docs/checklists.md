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

Unit suites (built by `tools/build-host.sh --test`, run directly):

- [ ] `build/gfx_test.exe` — columns, template, blitter minterms,
      pen semantics, RectFill minterm/pattern truth tables
- [ ] `build/blitter_test.exe` — all 256 minterms, COPYA, BSH
- [ ] `build/font_test.exe`, `build/pool_test.exe`,
      `build/dupfree_test.exe`

Probe modes (`gcc -mwindows -O1 -o build/probe_click.exe
@/tmp/build-host-objs.txt build/probe_click.c -lgdi32 -luser32`, then
`DP_PROBE=<mode> ./build/probe_click.exe`):

- [ ] `SCAN` — panel white-count grid (geometry sanity)
- [ ] `THUMB` — full-client 4px-block thumbnail (canvas/panel placement)
- [ ] `CLICK:313,134` — CLR button: DOWN inverts, UP restores (diff 0px
      in the 308..318 x 128..138 cell)
- [ ] `DIV` — magnify divider checkerboard after button 14 + canvas click
- [ ] `FRECT` — right-click button 6 bottom-right (IM_frect): feedback
      fills during drag, final fill on release
- [ ] `DRAW` — free-draw drag increases ink in the drag region
- [ ] `BURST` — 60-move fast drag: region changes, window responsive
- [ ] `FLOOD` — 800 rapid moves, then CLR click still restores (85px)
- [ ] `EARLY` — drag the instant the window appears (pre-settle)
- [ ] `SMOKE` — DRAW + FRECT in one launch

Intermittence watch (2026-12-10): user reports free draw/frect
sometimes dead on relaunch with busy cursor + stray vertical line.
Probe loops so far (THUMB x5, BURST x3, EARLY x3, FLOOD x1) are
deterministic-clean with synthetic input. Suspect real-mouse timing
vs startup/notice or a wedge synthetic PostMessage cannot reach.
If it wedges manually: note whether moving the mouse (no buttons)
ever unwedges it, and whether the vertical line is at the last
drag x. `DPTRACE` env (blitter.c) plus a debugger attach would
name the stuck stack.

Known blind spots (probe cannot judge yet):

- Canvas starts plane-0 white at LORES in all builds tested
  (`ea215ad`..HEAD); white pen on white canvas is invisible to the
  probe. Contrast-dependent checks need a dark pen picked first
  (`pick_dark_pen` in probe; palette coords still being mapped).
- Colors beyond plane 0 are invisible (PresentWindow shows plane 0).

Probe edit rule: trace experiments (e.g. RectFill env trace) go in,
run, and come back out before commit. Never commit a trace.
