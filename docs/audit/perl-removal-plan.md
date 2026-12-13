# PLAN: remove Perl/sed patching from the host build

Parent issue hash:18ab8d42. Children: hash:4eadde6c (sites 1-2),
hash:341cdea8 (sites 5-7), hash:1aae7479 (site 3), hash:fd3a0507
(site 4). Gradual: one site, one commit, verified before moving on.

## Rule (restated 2026-12-13, supersedes PLAN hard rule 1 wording)

- Generic `src/` logic is untouched. Upstream bugs are flagged, not
  fixed in place.
- Porting issues are flagged and fixed with `#ifdef PORTABLE_HOST`
  blocks in `src/` (precedent: PLAN step 8, six files) or in the
  port layer (`compat/`). Every such block carries a one-line reason.
- Invisible forks are banned: no build-time string surgery on
  generated copies. The port delta must be visible in `git diff`.
- Build tools: `sh` + `gcc` only. No Perl, no sed. gcc must come
  from a standalone MinGW/MSYS2 install, not the Strawberry Perl
  tree (delete the PATH export in `tools/build-host.sh:29` last,
  once gcc provenance is settled).

## Current inventory (7 sites in tools/build-host.sh)

| Site | Tool (line) | Target | Class |
|---|---|---|---|
| 1 | sed (44) | `build/s5/iff/packer.h` | upstream bug, port-owned header |
| 2 | sed (55) | `build/s5/iff/iff.h` | port seam (LE MakeID) |
| 3 | sed (86-87) | `build/gen/paintw.c`, `chproc.c` | port bug (BOOL width) |
| 4 | perl (73) | 9 files in `build/gen/` | port issue (BE data) |
| 5 | perl (102) | `build/gen/iffr.c` | port issue (BE ckSize) |
| 6 | perl (115) | `build/gen/iffw.c` | port issue (BE ckSize) |
| 7 | perl (123) | `build/gen/dpiff.c` | port issue (BE BMHD) |

Provenance: v1 build (8469f5b) had sed only. Perl entered with
4e1b20e (site 4), scaled in 22c1b1f (sites 5-7), site 6/7 extended
in 35591a7. All Codgent meta/muse-ember-1.1:free/max. Known cost:
anchor drift fails silently except for grep guards; 2026-12-12 took
three failed rounds on site 6 (pattern, scope, BEGIN clobber).

## Gates (every site, before commit)

1. `sh tools/build-host.sh --test` clean; all 5 suites OK
   (gfx, blitter, font, pool, dupfree).
2. `tools/hostcheck.sh` result recorded (site 1-2 changes the
   known-1-failure expectation; update PLAN.md in same commit).
3. Site-specific: iff sites -> rt_probe round-trip PASS on a
   `build/` copy (pixels 0 diff, CMAP equal, original hash
   unchanged); site 3 -> objdump shows movswl on ShiftKey in
   paintw.o; site 4 -> probe_click SCAN/THUMB icons correct.
4. `git diff src/` shows only the flagged `#ifdef` blocks for that
   site. No other file changes ride along.
5. Commit per site, explicit file list, no push without asking.

## Site 1-2 (hash:4eadde6c) - headers in place, zero src change

`compat/iff/` is port-owned. Fix both headers in place:

- `compat/iff/packer.h:30`: `extern PackRow(...)` ->
  `extern LONG PackRow(...)` (definition `src/packerf.c:47` is LONG).
- `compat/iff/iff.h:54`: MakeID -> LE form
  `((LONG)(d)<<24L | (LONG)(c)<<16L | (b)<<8 | (a))`.
- Delete s5 generation (build-host.sh:43-56), `-Ibuild/s5` from
  INC and test INC. iff sites 5-7 still generate meanwhile; their
  patches anchor on src text, unaffected by header source.
- Update PLAN.md: known-defects row for packer.h, hostcheck
  done-criterion (1 failure -> 0), step references to build/s5.

## Site 5-7 (hash:341cdea8) - iff swaps as #ifdef in src

Insert the current generated semantics verbatim, guarded:

- `src/iffr.c` before line 132 (`context->position +=
  sizeof(ChunkHeader);`): ckSize byte-swap block (generated form
  build/gen/iffr.c:132).
- `src/iffw.c` PutCkHdr (~247): header-copy swap before GWrite
  (generated `_h`/`_sw` block). PutCkEnd (~277): `LONG _psw;`
  decl after `WORD zero`, swap before the GSeek/GWrite chain,
  write `&_psw` (generated build/gen/iffw.c:276,283,286).
- `src/dpiff.c` after GetBMHD at 119 and 219: BMHD word swaps.
  At 314: swap, PutCk, swap-restore (generated build/gen/dpiff.c).
- Delete iffr/iffw/dpiff cases from build-host.sh. Keep iff.h
  LE MakeID (site 1-2) consistent: ckSize-in-LONG reads match
  only because IDs compare LE; do not revert either half alone.

## Site 3 (hash:1aae7479) - SHORT externs, decide by audit

Root cause: `keyjunk.c:11` defines `SHORT ShiftKey`;
`paintw.c:14`/`chproc.c:12` declare `extern BOOL`. Amiga
BOOL==short; host `compat/fakeos/exec/types.h:26` BOOL=int, so
the read spans ShiftKey+AltKey (0x10001) and Constrain locks.

- Option A (try first): `typedef short BOOL` in types.h. Audit
  first: every BOOL use in src/ and compat/portable/ (return
  values, struct fields, lattice.c). Risk: ABI vs Win32 BOOL
  (int) at any windows.h boundary; struct size changes.
- Option B (fallback): `#ifdef PORTABLE_HOST extern SHORT
  ShiftKey, Ctrl;` in paintw.c/chproc.c. Two lines, visible.
- Delete the sed case. Verify objdump + suites (gate 3).

## Site 4 (hash:fd3a0507) - chip byteswap, decide last

`tools/byteswap-chip.pl` swaps hex literals in `__chip`
SHORT/UWORD blocks (actbms, cursbms, cursor, dispnum, dotbms,
fnbms, palbms, penmenu, pgraph): BE words read bytewise
(BltTemplate, plane pointers) garble on LE without it.

- Option A: small C scanner (gcc-built in build-host.sh, writes
  build/gen/ copies). No Perl; fork stays but becomes boring,
  testable C with its own suite. Still generated copies - flag
  as transitional debt in the issue.
- Option B: `#ifdef` swapped-literal blocks in the 9 src files.
  Visible, large diff, merge-visible. Preferred end state.
- Option C: compat-owned copies of the 9 tables (move data).
- Decide after sites 1-3, 5-7 prove the pattern. Never mix with
  another site in one commit.

## Finish line

`grep -n "perl\|sed " tools/build-host.sh` empty except comments;
`tools/byteswap-chip.pl` deleted; Strawberry PATH export gone;
build from documented standalone gcc; PLAN.md hard rule 1 replaced
by the restated rule above. Parent hash:18ab8d42 closes then.
