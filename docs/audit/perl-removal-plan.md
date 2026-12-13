# PLAN: remove Perl/sed patching from the host build

Parent issue hash:18ab8d42. Children: hash:4eadde6c (sites 1-2),
hash:341cdea8 (sites 5-7), hash:1aae7479 (site 3), hash:fd3a0507
(site 4). Gradual: one site, one commit, verified before moving on.

## Rule

Rules live in `docs/audit/PLAN.md` Hard rule 1 (when editing is OK,
shared-file approval, no invisible forks). This file is inventory
and staging only - do not restate rules here. Build-tool target
for this plan: `sh` + `gcc` only, no Perl, no sed. gcc provenance
is out of scope: Strawberry PATH export stays (only working gcc
on this host; overridable, guarded by `command -v gcc`).

## Current inventory (7 sites in tools/build-host.sh)

| Site | Tool (line) | Target | Class |
|---|---|---|---|
| 1 | sed (44) | `build/s5/iff/packer.h` | decl bug, shared header (both builds) |
| 2 | sed (55) | `build/s5/iff/iff.h` | port seam, shared header (LE must be conditional) |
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

0. **Shared-file checkpoint.** If the site touches `compat/iff/`,
   `compat/fakeos/`, `compat/lattice.c`, `Makefile`, or `src/*.h`:
   stop, show the exact diff, get explicit user approval. Amiga
   branch must be byte-identical; host branch under
   `#ifdef PORTABLE_HOST`. Also verify the vbcc include path
   (`Makefile` `-Icompat`) still resolves every header.
1. `sh tools/build-host.sh --test` clean; all 5 suites OK
   (gfx, blitter, font, pool, dupfree).
2. `tools/hostcheck.sh` result recorded (site 1-2 changes the
   known-1-failure expectation; update PLAN.md in same commit).
   Note: hostcheck defines no `PORTABLE_HOST`, so it exercises
   only the Amiga branch of shared headers; spot-check the host
   branch with `-fsyntax-only -DPORTABLE_HOST` where relevant.
3. Site-specific: iff sites -> rt_probe round-trip PASS on a
   `build/` copy (pixels 0 diff, CMAP equal, original hash
   unchanged); site 3 -> objdump shows movswl on ShiftKey in
   paintw.o; site 4 -> probe_click SCAN/THUMB icons correct.
4. `git diff src/` shows only the flagged `#ifdef` blocks for that
   site. No other file changes ride along.
5. Commit per site, explicit file list, no push without asking.

## Site 1-2 (hash:4eadde6c) - PackRow LONG only; MakeID deferred to sites 5-7

`compat/iff/` is SHARED (vbcc Amiga + host gcc both `-Icompat`).
Gate 0 applies. Decision 2026-12-13 (user approved): PackRow LONG
only. iff.h restored pristine; LE MakeID stays generated in s5
until sites 5-7 swap ckID at the seams (read swap in iffr
GetChunkHdr, write-copy swap in iffw PutCkHdr - then s5 iff.h
generation dies with the Perl cases). Conditional MakeID was
rejected: seam swaps keep one BE ID space on both builds.

- `compat/iff/packer.h:30`: `extern PackRow(...)` ->
  `extern LONG PackRow(...)` (definition `src/packerf.c:47` is
  LONG). Endian-neutral, safe both builds. DONE, approved.
- `compat/iff/iff.h`: pristine BE, no edit. s5 LE generation
  stays in build-host.sh (packer s5 sed deleted, iff s5 kept).
- Update PLAN.md: known-defects row for packer.h, hostcheck
  done-criterion (1 failure -> 0).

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
- Delete iffr/iffw/dpiff cases AND s5 iff.h generation from
  build-host.sh. Add ckID seam swaps (see Site 1-2 decision):
  iffr GetChunkHdr swap ckID (+ subtype) after wholesale read;
  iffw PutCkHdr write swapped header copy. iff.h stays pristine
  BE; Amiga build unaffected (native order, no swaps).

## Site 3 (hash:1aae7479) - SHORT externs, decide by audit

Root cause: `keyjunk.c:11` defines `SHORT ShiftKey`;
`paintw.c:14`/`chproc.c:12` declare `extern BOOL`. Amiga
BOOL==short; host `compat/fakeos/exec/types.h:26` BOOL=int, so
the read spans ShiftKey+AltKey (0x10001) and Constrain locks.

- Option A (try first): `typedef short BOOL` in types.h.
  `compat/fakeos/` is SHARED (Amiga NDK types come from
  `$(NDK)/Include_H` on vbcc, fakeos types on host only): gate 0
  applies, and the audit must confirm fakeos types.h is never on
  the vbcc include path. Audit every BOOL use in src/ and
  compat/portable/ (return values, struct fields, lattice.c).
  Risk: ABI vs Win32 BOOL (int) at any windows.h boundary;
  struct size changes.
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
- Option C: host-only copies of the 9 tables under
  `compat/portable/` (never shared headers; gate 0 if any shared
  file is touched).
- Decide after sites 1-3, 5-7 prove the pattern. Never mix with
  another site in one commit.

## Finish line

no `perl`/`sed` patch invocations in `tools/build-host.sh`
(PATH export line excepted);
`tools/byteswap-chip.pl` deleted; PLAN.md hard rule 1 replaced
by the restated rule above. Parent hash:18ab8d42 closes then.
(Strawberry gcc PATH export intentionally kept - see Rule.)
