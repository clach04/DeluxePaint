# Step 8 review: open questions

Written after step 8 (commit b042083). `dpaint.exe` draws: the
CopyWNotice box, the control panel and the menu bar are on screen, and a
mouse move draws. This file is the list of decisions step 8 could not
make alone. Each question has the evidence, the options, and what I
recommend.

Read `PLAN.md` first for the rules and the done-criteria.

## 1. The message pool leak (highest priority)

`src/` does not reply to every message it takes, and the 64-message pool
in `compat/portable/input.c` drains.

    pane.c:157   message = GetPushBMsg();      /* keeps one message */
    pane.c:176   /* ClearPushB() { ... ReplyMsg(pushBMsg); ... }  */
                 ^ commented out in the drop

`CheckForKey` (pane.c:157) stores the message it took in `pushBMsg` and
returns. `getch` (pane.c:190) is the only thing that replies it, and it
runs only when a key is consumed. So every key that is looked at and not
consumed leaks one message.

Measured: the pool reports exhaustion on a normal run. Before step 8 the
assert at `PortableAllocMsg` fired as a modal dialog; it now reports once
on stderr and drops the event, so the program keeps running.

Options:

- **A. Leave it.** The program runs; input is dropped once the pool is
  empty, which means the keyboard stops responding after ~64 events. Not
  acceptable for anything past a status check.
- **B. Grow the pool.** `MAX_MSGS` 64 -> 4096. One line, no src/ change.
  The leak is still unbounded, so it is a slower version of A.
- **C. Fix it in src/.** Uncomment `ClearPushB` and call it where the
  message is dropped. Two lines under `PORTABLE_HOST`, but it changes
  behaviour the drop chose, and I do not know why `ClearPushB` was
  commented out.
- **D. Reclaim in the portable layer.** Have `GetPushBMsg`'s message
  replied when the next one is fetched. `GetPushBMsg` is src/, so this
  needs a guard there too.

Recommendation: **C, but only after answering why `ClearPushB` was
commented out.** If it was commented out because replying there caused a
double-reply, the fix is different. I did not change it.

## 2. `PushGrDest(mainRP, ...)` before `mainRP` is assigned

`src/dpinit.c:272` calls `PushGrDest(mainRP, &mainBox)`;
`src/dpinit.c:428` assigns `mainRP = mainW->RPort`. So the first push
gets NULL. The existing guard in `pgraph.c` now substitutes a stand-in
RastPort.

The question the plan already flagged: **is this a real bug in the drop,
or did the original build have `mainRP` assigned earlier?**

Evidence either way: the drop is the 1986 release and the Amiga build
works, so either the assignment order was different in the original or
`PushGrDest` tolerated NULL. I cannot tell which from the drop alone.

Recommendation: leave the guard, and record it as a drop defect rather
than a portable gap. Reordering `dpinit.c` is a one-line move if it turns
out to be the bug, and it is not mine to make.

## 3. How much of the blitter to implement next

Step 8 did the minimum: constant fill, one- and two-source minterms, row
masks. Three things report and draw nothing:

| Missing | Who needs it | Blast radius |
|---|---|---|
| 3-source minterms (`ADD_ABC`, `CARRY_ABC`, `POST_CARRY_ABC`) | `blend.c:69-75` (`BlendBM`), `shade.c:101-111` | Smear and Blend tools do nothing |
| Fill pattern (`curFilPat`, `blitops.c:81`) | `PatHLine` with a pattern | Patterned fills are solid |
| `bltcon1` shift/ash | `maskblit.c:144` | Brush dabs at an unaligned x are wrong |

Recommendation: **3-source minterms next.** They are the largest missing
piece, they are pure minterm work on top of what exists, and `blend.c`
and `shade.c` are self-contained. `bltcon1` is the smallest and could go
with them. The fill pattern needs `curFilPat` plumbed through, which is
more than a minterm.

## 4. Text is still a no-op

`Text` and `TextLength` in `gfx.c` are stubs (`TextLength` returns
`len * 8`). The menu bar labels and the notice text do not appear.

`compat/portable/font.c` already opens a real Win32 font and keeps the
metrics on the RastPort. So the font is there; only the rasteriser is
missing.

Recommendation: **after the blitter is complete.** Text is a separate
engine (glyph raster to a 1bpp plane) and does not depend on the blitter,
but it is a bigger piece than the remaining blitter work and the drawing
tools matter more for a status check.

## 5. The `ar` seam is a macro, and macros are a blunt instrument

`ar` is `#define ar PortableBlitter()` in two files. It works, and it is
the only C construct that turns a store into a call, but:

- Any future variable or parameter named `ar` in those two files would be
  rewritten by the preprocessor.
- The two files each repeat the declaration rather than sharing one.

Recommendation: leave it. A shared header would have to name
`BlitterRegs`, which is src/'s type, and `src/prism.h` is the only place
that type is in scope for both. Not worth a src/ change.

## 6. `hostcheck` is at 1 failure, not 2

`PLAN.md` says 2 known failures; step 8 is at 1. The second
(`palette.c:287` `&_TestFont` in a static initializer) was fixed in
commit c41b55d by adding the missing `0`.

Recommendation: update the plan's "Known defects" table to match. One
line, documentation only.

## 7. Untracked files in the tree

`.issues/`, `done.txt`, `dump.txt`, `keyboard_guide.txt`, `setenv.bat`,
`todo.txt`, `trace.txt` are untracked. They predate this session.

Recommendation: **not my call.** Left alone.

## What I recommend as the next step

1. Answer question 1 (the pool leak) -- it is the only thing that stops
   the program being usable past a status check.
2. Then 3-source minterms (question 3), which finishes the blitter.
3. Then text (question 4).

Questions 2, 5, 6 and 7 are documentation or judgement calls that do not
block.