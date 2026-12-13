# PLAN: DeluxePaint on Windows, src/ untouched

Read this file first, then `CONTEXT.md`. Everything needed to start is
here. Do not re-audit; the audit is done and referenced below.

## Hard rules

1. **When editing is OK.** This project has two builds sharing
   most files: host gcc (`tools/build-host.sh`, `-DPORTABLE_HOST`)
   and vbcc Amiga (`Makefile`, `-Isrc -Icompat`). Edit rights
   differ by file class. When in doubt, stop and ask - asking is
   always cheaper than a broken cross-build.
   - `compat/portable/` (host-only Win32 layer): edit freely.
     Never referenced by the Amiga build.
   - `src/*.c` (generic logic): never change behaviour. Upstream
     bugs are flagged here and in issues, not fixed in place.
     Porting seams only: `#ifdef PORTABLE_HOST` blocks with a
     one-line reason (precedent: step 8 guards in blitops,
     maskblit, pgraph, modes, box, magwin, prism.h). Two known
     defects stay as they are (see "Known defects").
   - Shared files - `compat/iff/`, `compat/fakeos/`,
     `compat/lattice.c`, `Makefile`, `src/*.h`: **explicit user
     approval before any edit, every time.** Both builds consume
     them (`Makefile` `-Icompat`, host build `-Icompat`). "Port-
     owned" does not mean host-only. Show the exact diff first.
     Host differences go in `#ifdef PORTABLE_HOST` branches with
     the Amiga branch byte-identical; never replace shared
     behaviour unconditionally (2026-12-13: unconditional LE
     MakeID in `compat/iff/iff.h` would reverse every chunk ID
     on m68k; caught before commit).
   - No invisible forks: no build-time string surgery on
     generated copies. The port delta must be visible in
     `git diff` (see `docs/audit/perl-removal-plan.md`).
2. **ASCII only** in everything you write.
3. **Never `git commit`, `git push`, `git add -A`, or `git add .`.**
   List files explicitly. Commit only when asked.
4. **Verify with commands, not claims.** After every step run the
   checks in that step and paste the result.
5. **Set PATH first**, every shell:
   `export PATH="/c/compilers/strawberry-perl-5.38.2.2-64bit-portable/c/bin:$PATH"`
6. **One step at a time.** Do not start step N+1 before step N's
   done-criteria pass.

## Context you need

- Target: Windows, Win32/GDI, gcc 13.1.0 (MinGW-w64, from Strawberry
  Perl). GDI verified working on this host: `gcc -mwindows x.c -o x.exe
  -lgdi32 -luser32`, imports GDI32/KERNEL32/msvcrt only.
- The program is 78 K&R C files that include `system.h`, which includes
  the Amiga NDK. `src/` calls Amiga APIs directly and reads Amiga struct
  fields. The port works by providing those headers and
  implementations under `compat/`; generic `src/` logic never changes
  (only flagged `#ifdef PORTABLE_HOST` seams - see Hard rule 1).
- The portable layer must be **shaped like Amiga**, not like Win32:
  `struct RastPort` keeps `BitMap*`, `FgPen`, `DrawMode`, `minterms`;
  GDI calls happen inside `BltBitMap`, `Text`, `RectFill`.
- Amiga model: 1 bit per pixel, one `PLANEPTR` per depth, `Rows *
  BytesPerRow` bytes each. GDI model: DIB, 1/4/8/16/32 bpp. A 1bpp DIB
  matches the plane layout exactly; deeper modes need a conversion or
  N separate 1bpp DIBs. Decide at step 5, not now.
- VDC is fixed 640x400. The code reads `screenBox` once at startup.

## Done criteria that apply to every step

- The step's files exist and compile with the command given.
- `./tools/hostcheck.sh` reports 0 failures (PackRow fixed in
  `compat/iff/packer.h`, hash:4eadde6c; was the known 1 failure).
- `src/` diffs contain only flagged `#ifdef PORTABLE_HOST` blocks
  (Hard rule 1); shared-file diffs only with recorded approval.

## Steps

### 1. Baseline

Confirm the starting state.

    export PATH="/c/compilers/strawberry-perl-5.38.2.2-64bit-portable/c/bin:$PATH"
    ./tools/hostcheck.sh
    git status --short

Done: 0 failures (PackRow defect fixed in place, hash:4eadde6c;
historically 1 failure, named in "Known defects").
Nothing else modified.

### 2. S3 display, window only

Files: `compat/portable/display.h`, `compat/portable/display.c`.

Implement, with Amiga names: `OpenScreen` `CloseScreen` `OpenWindow`
`CloseWindow` `MoveWindow` `SizeWindow` `ShowTitle` `SetMenuStrip`
`ClearMenuStrip` `OnMenu` `OffMenu` `SetPointer` `ClearPointer`.

Design: one `WinMain`, one window class, one 640x400 client area. The
screen is a 1bpp DIB section; `OpenScreen` creates it, `OpenWindow`
creates the window and stores the DIB. `SetPointer`/`ClearPointer` are
no-ops (v1). Menus: create a Win32 menu from the `struct Menu` /
`struct MenuItem` trees; `SetMenuStrip` attaches it.

Done: a test `main` that opens a window, fills the DIB, and blits it
with `BitBlt` compiles and runs; the window shows the pattern and
closes on Escape.

### 3. S4 input

Files: `compat/portable/input.h`, `compat/portable/input.c`.

Implement: `CreatePort` `DeletePort` `FindPort` `AddPort` `RemPort`
`GetMsg` `ReplyMsg` `Wait` `FindTask` `Forbid` `Permit`, plus
`MouseBut` (raw CIA replacement).

Design: one message port per window, fed from `WM_`-handlers into
`struct IntuiMessage`. `Wait` blocks on a Win32 event that the handler
pulses; `GetMsg` pops from a queue. `MouseBut` returns bit 1 for left
button, bit 2 for right, from `GetKeyState`.

Done: `PListen`'s loop compiles and a test posts a key and a mouse
event and reads both back.

Step 3 is done (commit 466b043). Two constraints it established, both
learned the hard way:

- **No pump thread.** One thread owns the message queue, so `Wait` pumps
  it itself: `Wait` calls `PortablePumpWait` between bounded waits
  (`WAIT_SLICE`, 20 ms). `PortablePumpWait` lives in `display.c`, not
  `input.c`, because that is where the window and the quit flag are.
  `input.c` only waits. Do not move it back into `input.c`: that pulls
  `display.c` into `input_test`'s link.
- **No Win32 types in a portable header.** `hostcheck` force-includes
  `amiga-stubs.h` into every `src/` file without `windows.h`, so
  `portable/*.h` must not name `DWORD`, `HWND`, `HANDLE` and the rest.
  `PortablePumpWait(unsigned long ms)`, not `DWORD`. `BOOL` is fine: it
  comes from `exec/types.h`, not `windows.h`. Naming `DWORD` broke all
  78 hostcheck files at once.

Also: a portable `.c` that calls into `display.c` must link `display.c`.
`input_test.c` links `display.c gfx.c mem.c` for that reason.

### 4. S5 dos and fonts

Files: `compat/portable/dos.h`, `compat/portable/dos.c`,
`compat/portable/font.h`, `compat/portable/font.c`.

Implement: `Open` `Read` `Write` `Seek` `Lock` `UnLock` `Examine`
`ExNext` `IoErr` `DeleteFile` `Rename` `CurrentDir` `DateStamp`
`OpenDiskFont` `CloseFont` `AvailFonts` `RemFont`.

Design: `BPTR` is an `int` index into a table of `FILE*`; `Lock` is a
`char*` path; `Examine`/`ExNext` fill `struct FileInfoBlock` from
`FindFirstFile`. Fonts: `CreateFontIndirect`, `TextOut`,
`GetTextExtentPoint32`. Until step 6, `TextLength` stays `len * 8`.

Done: load and save a 1bpp IFF round-trips through `src/dpio.c` logic
in a test harness.

### 5. S6 exec and timer

Files: `compat/portable/exec.h`, `compat/portable/exec.c`.

Implement: `AllocMem` `FreeMem` `AvailMem` `CopyMem` (already in
`mem.c`, move or wrap), `OpenDevice` `CloseDevice` `DoIO` `SendIO`
`AddIntServer` `RemIntServer`, `OpenLibrary` `CloseLibrary`.

Design: `timer.device` is a thread or `SetTimer` posting
`WM_TIMER`; `TR_ADDREQUEST` arms it. `AddIntServer` is a no-op that
returns FALSE (palette cycling stays cut in v1). Libraries are a
table of names to `HMODULE`.

Done: `InitTimer`/`SetTimer`/`KillTimer` compile and a test gets a
tick.

### 6. Wire the headers (do this BEFORE steps 3-5)

Moved ahead of steps 3-5. Step 3 cannot be written cleanly without it:
`input.c` needs `Node`, `List`, `MsgPort`, `Message` and `Process`, and
with the stubs still declaring them the only way to compile was to
declare a second copy inside `input.c`. Two definitions of one struct in
one program is a latent segfault, and it fired.

Edit `compat/fakeos/amiga-stubs.h` so it includes `portable/gfx.h`,
`portable/display.h` and `portable/input.h`, and delete the duplicated
struct declarations. This is the only edit to `compat/fakeos/`.

Constraints measured while attempting this, all of which the step must
respect:

- `hostcheck` force-includes `amiga-stubs.h` into every `src/` file and
  does NOT include `windows.h`. No portable header may name a Win32
  type. `display.h` therefore declares `PortableInit(void *)` and
  `PortableHwnd` returning `void *`; `display.c` casts. Done.
- `amiga-stubs.h` uses `struct Message`, `MsgPort`, `IntuiMessage`,
  `List` and `Node` before the end of the file, so the portable headers
  must be included near the TOP, not appended before `host-decls.h`.
  `Node` and `List` have no portable counterpart and stay in the stubs;
  `portable/input.h` needs `List`, so the include order is
  `portable/input.h` first (it forward-declares what it needs), then the
  `List` definition, then the rest.
- `BYTE`/`WORD` stay guarded in `exec/types.h` by `#ifndef OSAPI_H`.
  That is the other half of the `osapi.h` fix and does not change.

Done: `./tools/hostcheck.sh` reports 0 failures (was 1, PackRow);
`gcc -c` on every
`compat/portable/*.c` succeeds.

Step 6 is done (commit 1573f0c). `amiga-stubs.h` includes
`portable/{mem,gfx,display,input}.h` at the top and the duplicated
structs and constants are gone: 22 shared structs, one definition each.
`Node`, `List`, `MsgPort`, `Message` and `Process` are defined in
`amiga-stubs.h` only, and `portable/input.h` forward-declares them.
`portable/input.c` includes `amiga-stubs.h` so it sees the same
definitions `src/` does. Do not reintroduce a second copy of any of
them: that is a latent segfault and it fired during the S4 bring-up.

### 6a. Steps 3-5, in the order 3, 4, 5

Unchanged from the original plan, now built on one definition of each
struct.

Step 3 is done (commit 466b043); steps 4 and 5 remain.

### 7. First link

Add a `portable/main.c` that calls `DPInit`, `NewIMode(IM_draw)`, and
`PListen`, and link all of `src/*.o` + `compat/portable/*.o` +
`compat/lattice.o` with `-mwindows -lgdi32 -luser32`.

Done: `dpaint.exe` builds. It may not draw yet; the criterion is that
it links and starts.

Part 1 is done (commit db94880). `portable/main.c` exists and is the
Win32 entry point: `-mwindows` makes ld look for `WinMain` and src/ has
none, its `main()` being `src/prism.c:267` and K&R. main.c calls
`PortableInit` with the real `HINSTANCE` -- nothing in src/ calls it, and
without it `RegisterClass` fails with 126 -- then `main(argc, argv)`.

Two link defects it exposed, both in the portable layer and both fixed:
`MouseBut` was defined in both `src/mousebut.c:14` and `portable/input.c`
(src/ owns it; the portable copy is gone and `UpdateCia` is exported as
`PortableUpdateCia`), and `Open` `Close` `DeleteFile` were undefined
because `portable/dos.c` compiles them as `Amiga*` and the alias block
covered only `Read` and `Write`.

`dpaint.exe` does NOT link yet. 21 symbols are undefined, all Intuition
or graphics calls from src/ with no portable seam. src/ is untouched by
this and must stay that way; the fix is stubs or minimal
implementations under `compat/`, which is the same policy that produced
`compat/lattice.c` for `bootit` and `lfmult`.

The 21, in the groups `docs/audit/amiga-api-gaps.md` already implies.
"Cut" means the v1 feature is absent, so the stub returns failure and
the caller's own error path runs.

Never defined anywhere, no NDK equivalent, need a local definition:

    ITEMNUM MENUNUM SUBNUM   src/menu.c:396-398   Lattice-era intuition
                                                 menu decoding helpers
    BNDRYOFF                 src/pgraph.c:281, src/prism.c:251
                                                 graphics layers call
                                                 dropped from the drop

Graphics, real or cut per the v1 list:

    SetRGB4   (5 sites)  LoadRGB4 (3)  GetRGB4 (3)   palette: cut, so
                                                     these are no-ops
                                                     that leave the
                                                     default palette
    SetFont   (2)                                    real: portable/font.c
                                                     already has the
                                                     TextFont, this is
                                                     the SetFont call
    WaitTOF   (2)                                    beam sync: cut
    Flood     (5)                                    flood fill: step 8
                                                     draws, so a no-op
                                                     that returns
                                                     without filling

Intuition, all cut in v1 (requesters, Workbench, gadgets):

    RefreshGadgets (4)  AddGadget (4)  ModifyIDCMP (4)
    Request (2)  AutoRequest (1)  InitRequester (2)  GetPrefs (1)
    OpenWorkBench (2)  CloseWorkBench (1)  WBenchMsg (1)
    PutDiskObject (1)

None of these is step 7 work in the sense of new design: each is a
stub with a comment saying which v1 cut it belongs to, except `SetFont`
and the four never-defined macros, which need a real definition. The
open question for review is whether `Flood` and the palette calls should
be stubs now or wait for step 8, since step 8 is what makes drawing real
and a no-op `Flood` is indistinguishable from a broken one until then.

### 8. Draw loop

Make `BltBitMap`, `RectFill`, `WritePixel`, `ReadPixel` real on the
DIB, and present with one `BitBlt` per invalidate. Text stays a no-op.

Done: the copyright notice from `CopyWNotice` appears (rectangles and
pixels only), and a mouse move draws a pixel.

Step 8 is done. `dpaint.exe` (358 KB) links, starts and draws: the
CopyWNotice box, the control panel and the menu bar are on screen, and a
mouse move draws. The seam is the blitter, not a software
`HLineBlt`/`RectFill` in gfx.c: `src/` drives the blitter itself (65
`ar->field` writes, per-plane loops, minterms, three-source minterms for
smear and blend), so a second drawing path would leave those writes with
nothing to do and two engines to keep in step.

Under `PORTABLE_HOST`, `src/blitops.c:23` becomes

    BlitterRegs *ar() { return PortableBlitter(); }

and every `ar->field` is that call followed by the access, which C has
always allowed. A function is used because a plain pointer cannot
intercept the store to `bltsize` -- the register that starts the blit --
and C has no operator overloading; both were measured, not assumed. The
blit runs from `WaitBlit` (`compat/portable/gfx.c`), which `src/` calls
immediately after every `bltsize` store, so the order is the hardware's:
store, then the blit is complete before the registers are reused.

`compat/portable/blitter.c` implements all 256 minterms from the minterm
byte, the constant path (`HLineBlt`'s solid branch, `RectFill`), and the
row masks (`fwmask`/`lwmask`). Not implemented, reported once on stderr
and nothing drawn: three-source minterms (`ADD_ABC`, `CARRY_ABC`,
`POST_CARRY_ABC`, so the smear and blend tools), the fill pattern
(`curFilPat`), and `bltcon1` (the shift/ash `MaskBlit` needs). Text stays
a no-op.

Six src/ guards were added, all `#ifdef PORTABLE_HOST`, all recorded
here rather than papered over:

| Where | Defect |
|---|---|
| `src/blitops.c:23`, `src/maskblit.c:22` | `ar` points at the Amiga blitter at 0xDFF040, unmapped on the host |
| `src/pgraph.c` | extended the existing guard: `curRP` itself, not only `canvas.bm`. `SolidPattern` -> `SetAfPt(curRP,..)` faults on NULL |
| `src/modes.c:46` | `curob` is NULL until `UsePen`/`UseBrush` runs, neither of which runs during `DPInit`; the first mouse move faults in `UpdtSibs` |
| `src/box.c`, `src/magwin.c`, `src/prism.h` | `MakeBox`, `BoxTwoPts`, `BoxThreePts`, `UpdtSibs` take or return `Box*` with no prototype in scope, so the caller assumes `int` and truncates the pointer to 32 bits (`cltq` after the call). Invisible on a 32-bit m68k, fatal on Win64 |

Two portable-layer defects were found and fixed by the bring-up:
`BltClear` took the Amiga blit-size word pair `(rows<<16)|bpr` as a byte
count and memset 7 MB off a 5-plane screen, and `rp->minterms` was never
allocated although `src/` writes it in `SetXorFgPen`.

Open questions are in `docs/audit/STEP8-REVIEW.md`.

Four follow-ups landed after step 8, all verified on the host:

- **Quit and menu labels** (commit 4ecb3ec). No menu item was added and
  none was needed: `src/` already has Quit as item 7 of the Picture
  menu (menu.c:83, :125), and `picProc[7]` is `PaneStop` (menu.c:160),
  the only thing `PListen` breaks on (pane.c:101, :279). What was
  missing is that nothing reached it. `src/` sets BORDERLESS, so the
  window now keeps WS_SYSMENU but no caption -- the close box and Alt+F4
  work -- and all three close paths (WM_CLOSE, VK_F4, WM_SYSCOMMAND
  SC_CLOSE) post the MENUPICK for `(0 << 5) | 7`, which is that item.
  `CLOSEWINDOW` is not a quit: `src/` *clears* `stopFlag` on it
  (pane.c:413). Separately, `BuildMenu` read `SelectFill`, which is the
  selected-state text and NULL for every item; it reads `ItemFill`, the
  label. 26 items, 0 blank.
- **3-source minterms** (commit ac1738a). `ADD_ABC`, `CARRY_ABC` and
  `POST_CARRY_ABC` need no special case: the minterm byte already has a
  bit for 111, so the only thing missing was a fourth channel read.
  `bltcon1` and the fill pattern (`curFilPat`) still report and draw
  nothing.
- **Key code left as the Win32 virtual key** (commit d9ddbf1).
  `MapVirtualKey(VK, MAPVK_VK_TO_VSC)` looks like the repair for
  `CharFromKeyCode` (keyjunk.c:75), which indexes `unshChars[]` in raw
  key order. Measured, it is wrong: PC set-1 and Amiga raw codes are
  different tables, and on this host A gives 0x1e which `src/` reads as
  '2', D gives 0x20 read as 'a'. The measurement is recorded at
  display.c:183-196. Needs a decision, not another guess.
- **The message pool leak is fixed** (commit 1c4a919), and it was not
  the leak STEP8-REVIEW.md question 1 describes. `src/` does not fail to
  reply a message; it replies some TWICE. `CheckForKey` (pane.c:159)
  replies the message it parked and `DoMessage` (pane.c:428) replies the
  message it was handed, which is the same block when the parked one is
  what `PListen` dispatched. A double reply links one block into the
  free list twice, so two callers share a message and the list grows
  past `MAX_MSGS` -- which is why the exhaustion report never fired and
  why every attempt to fix it in `src/` failed. Measured before: 100
  keystrokes put 147 blocks into a 64-block pool. `ReplyMsg` is now
  idempotent. After: 0 exhaustions in 200 keystrokes, in 300 keys +
  300 moves, and in 400 moves. `compat/portable/pool_test.c` and
  `dupfree_test.c` pin the contract; the latter fails on the previous
  code with a block handed out twice.

The next piece is **`bltcon1` BSH** (`maskblit.c:153`), then the fill
pattern, then text. `docs/audit/NEXT-SESSION.md` has the detail,
including why the first two blitter test harnesses produced wrong
answers: `PortableBlitter()` runs a pending blit, so a harness that
writes `bltsize` before the other fields runs the previous case's
pointers with this case's size.

### 9. Cuts confirmed

Verify each v1 cut returns failure rather than crashing: palette
cycling, printer, Workbench icons, requesters, overlays, beam sync.

Done: a checklist in the commit message, each line marked verified.

Step 9 task 1 is done (commit `9d47bf8`): all 26 menu items probed
one process per item — no crash, no hang, Quit works, ESC dismissable.
Follow-ups since (`560ef6c` menu enabling, `eeaa80a` pen/minterm
semantics, `4e1b20e` __chip byte-swap, `39819d6` 8x8 font, `27e19fb`
presentation flip + menu offset) are recorded in
`docs/audit/NEXT-SESSION.md`, which also lists the current open
visual issues (panel placement, strip "Color" text, palette pane,
tool clicks). Read that file first in a new session.

## Known defects (do not fix)

| Where | Defect |
|---|---|
| `compat/iff/packer.h:30` vs `src/packerf.c:47` | `PackRow` declared `int()`, defined `LONG`. FIXED in place (hash:4eadde6c); was the only one `hostcheck` reported |
| `src/dpinit.c:98,315,341` | `IntuitionBase` is `long`, passed to `CloseLibrary` |
| `src/dpinit.c:28-30` | empty-parameter redeclarations of `OpenWindow` `Intuition` `OpenScreen` |
| `src/mousebut.c:11` | duplicate `extern volatile struct Custom custom;` |
| 9 files, 48 sites | `__chip` (handled by `compat/fakeos/__chip.h`) |
| `src/palette.c:149-152` | `MAXBODY` undefined anywhere (stub uses `0xffff`) |

Fixed since the table was written, kept here so the history is not lost:
`src/palette.c:287` `&_TestFont` in a static initializer (commit
c41b55d, the missing `0`). That is why `hostcheck` was at 1 failure and
not 2. PackRow then took it to 0 (hash:4eadde6c).

## v1 cuts (feature absent, file still compiles)

Palette cycling, printer, Workbench icons, the three requesters
(`fnreq.c`, `symreq.c`, `dosymreq.c` paths), overlays, beam sync, raw
bitmap I/O menu.

## Where things are

    CONTEXT.md                        glossary
    docs/audit/amiga-api-gaps.md      the audit, classes A-F
    docs/audit/host-stub-headers.md   hostcheck recipe, defect list
    docs/audit/portable-v1-plan.md    seams, cuts, open questions
    compat/fakeos/                    stub NDK headers (hostcheck)
    compat/portable/                  the port (mem, gfx done)
    tools/hostcheck.sh                the check
    src/                              generic logic READ ONLY
                                      (flagged #ifdef seams only,
                                      Hard rule 1)