# Next session: blitter bltcon1 (BSH), and a harness that does not lie

Read `docs/audit/PLAN.md` first, then `CONTEXT.md`, then this file.

## State

HEAD `1c4a919`. Tree clean. Steps 1-8 done, plus three follow-ups:
quit + menu labels (`4ecb3ec`), 3-source minterms (`ac1738a`), plan
update (`89a5330`), idempotent `ReplyMsg` (`d9ddbf1`, `1c4a919`).

`dpaint.exe` (358659 bytes) draws, quits on WM_CLOSE / Alt+F4 /
Alt+Space -> Close, 26 menu items with labels and 0 blank.
`hostcheck` is 1 failure (`src/packerf.c` `PackRow`), which is the
known defect. `src/` is clean apart from the one accepted
`#ifdef PORTABLE_HOST` block in `CheckForKey` (`pane.c:161-172`).

## What was in progress: bltcon1 BSH

Goal: `maskblit.c:153` writes `ar->bltcon1 = ash` where
`ash = shift<<12`, so BSH (the high nibble) is the only part `src/`
uses. Without it a brush dab at an unaligned x is wrong.

The intended change in `compat/portable/blitter.c` is small: drop the
`if (gRegs.bltcon1 != 0) { BlitFault(...); return; }` line at :244,
read `bsh = (con1 >> 12) & 0xf`, and shift B left by BSH as it is
fetched, taking the low BSH bits from the next word of the same row.

That part is written and was working. What blocked it is the TEST, not
the blitter. Do not trust any blitter test result from the previous
session, including the ones that printed ALL OK.

## Why the tests lied (read this before writing a test)

`PortableBlitter()` runs the pending blit when `bltsize != 0`
(blitter.c:170-181). `src/` writes the whole register file and
`bltsize` LAST (`blitops.c:88-99`), so that is correct for `src/`.

A test that writes `bltsize` first, or that leaves a `bltsize` pending
from the previous case, gets the PREVIOUS case's pointers with THIS
case's size. Every case then reads as all-zero and the model reports a
mismatch. Two harnesses were written on top of that and both produced
confident, wrong output.

The earlier `blitops`-based checks that printed ALL OK were run against
a blitter.c that had been edited to NOT drain in `PortableBlitter()`.
That edit was reverted. So those results do not describe HEAD.

Requirements for a test that can be believed:

1. Prime the seam: set `bltsize = 0` and call `PortableBlitQueue()`
   before the first case, so nothing is pending.
2. Write every field, then `bltsize`, then `PortableBlitQueue()` --
   src/'s order. Never write `bltsize` first.
3. `bltsize` is `(rows-1) | ((words-1) << 6)`. A 1-word row is width
   0, which is ALSO "no blit pending", so the smallest row that blits
   at all is 2 words. Use 4 words by 2 rows.
4. Check against a bit-at-a-time model written from the minterm byte,
   never against the implementation.
5. Prove the harness first: a COPYA (minterm 0xf0) of 0xffff must
   produce 0xffff. If that fails, the harness is wrong, not the
   blitter. Do this before any minterm sweep.

`compat/portable/pool_test.c` and `dupfree_test.c` are trustworthy:
they drive the pool directly and both pass on HEAD.

## Build recipe

    export PATH="/c/compilers/strawberry-perl-5.38.2.2-64bit-portable/c/bin:$PATH"

    CF="-c -O1 -DDOWB -DPORTABLE_HOST -m64 -mwindows -Isrc -Icompat -Icompat/fakeos -Ibuild/s5"
    # src/ and compat/: add -include compat/fakeos/amiga-stubs.h -include compat/fakeos/__chip.h
    #          and, for all but compat/lattice.c, -include compat/fakeos/printf-stub.h
    # compat/portable/: no force-includes
    # -Ibuild/s5 BEFORE -Isrc (packerf.c PackRow); build/s5/iff/packer.h is
    #          compat/iff/packer.h with PackRow's return type fixed to LONG

    cp build/objs/prism.o build/prism_src.o
    objcopy --redefine-sym main=SrcMain build/prism_src.o   # never in src/
    ls build/objs/*.o | grep -v "objs/prism.o" > /tmp/objs.txt
    echo build/prism_src.o >> /tmp/objs.txt
    gcc -mwindows -o build/dpaint.exe @/tmp/objs.txt -lgdi32 -luser32
    rm -f build/prism_src.o

## How input is tested (not in AGENTS.md)

No documentation of this exists in the repo. It is a test-only `.c`
file kept OUTSIDE the project (in `/tmp`), compiled with a
`__attribute__((constructor))` that starts a thread. The thread waits
for the window, then posts messages:

    Sleep(6000);
    h = FindWindowA("DeluxePaintPortable", NULL);   /* the class, not the title */
    PostMessageA(h, WM_KEYDOWN, vk, 0);
    PostMessageA(h, WM_KEYUP,   vk, 0);

Link it with a second constructor that posts WM_CLOSE after ~5 s, so
the run ends by itself:

    gcc -mwindows -o /tmp/t.exe @/tmp/objs.txt /tmp/keys.o /tmp/autoclose.o -lgdi32 -luser32

Then run it in the background, sleep, and read the log. The window
class is `DeluxePaintPortable` (display.c:34); the title is src/'s and
is not reliable. `FindWindowA` with the class works.

To count pool traffic, add a temporary counter to a COPY of input.c
and remove it before committing. Never leave instrumentation in the
tree.

## Open questions, in the order I would take them

1. **bltcon1 BSH**, as above. `compat/`-only.
2. **Fill pattern** (`curFilPat`, `pgraph.c:91` -> `blitops.c:91`).
   Needs plumbing, not just a minterm.
3. **Text** (review question 4). `font.c` already opens a real font and
   keeps metrics; only the rasteriser is missing. Puts labels on the
   menu bar and the notice on screen.
4. **Step 9**, cuts confirmed, then review questions 2, 5, 6, 7 which
   are documentation.

## Do not re-litigate

- The pool leak was a DOUBLE REPLY, not a message `src/` never
  returned. Fixed by making `ReplyMsg` idempotent (`1c4a919`).
  Measured before: 100 keystrokes put 147 blocks into a 64-block pool.
  After: 0 exhaustions in 200 keystrokes, 300 keys + 300 moves, and
  400 moves.
- The key code stays the Win32 virtual key. `MapVirtualKey` gives a PC
  set-1 scan code, which is a DIFFERENT table from src/'s Amiga raw key
  codes (measured: A gives 0x1e, which src/ reads as '2'). Recorded in
  display.c:183-196. Needs a decision, not another guess.
- No menu item was added for the quit. src/ already has Quit as item 7
  of the Picture menu (`menu.c:83`) and `picProc[7]` is `PaneStop`.
  The fix was reaching it.