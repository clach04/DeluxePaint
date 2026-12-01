# Next session prompt: step 8 follow-up (quit + menu items)

Paste this as the first message of the next session.

---

Read docs/audit/PLAN.md and follow it as directives. Then read CONTEXT.md
and docs/audit/STEP8-REVIEW.md.

Hard rules:
- Never edit anything under src/ except guarded #ifdef PORTABLE_HOST blocks.
  Ask before adding one.
- ASCII only in files you write.
- Never git commit, push, add -A, or add . ; list files explicitly.
- Set PATH first:
  export PATH="/c/compilers/strawberry-perl-5.38.2.2-64bit-portable/c/bin:$PATH"
- Use gmake, not make.
- Verify each step with the commands it lists and paste the output.
- One step at a time.

State: commit 392decd. Steps 1-8 done. dpaint.exe draws (CopyWNotice box,
control panel, menu bar). Two regressions were reported by the user after
step 8 and are NOT yet fixed:

1. **Cannot quit.** There is no window decoration at all (no title bar, no
   close button) and Alt+F4 does nothing. src/ sets BORDERLESS
   (dpinit.c:418) which the portable layer maps to WS_POPUP, so there is no
   close box. PListen (pane.c:279) only breaks when stopFlag is set, and
   CLOSEWINDOW *clears* stopFlag (pane.c:413) rather than setting it, so
   closing the window never ends the loop. gDone in display.c is never
   consulted by src/.

2. **Menu items are blank.** The menu bar shows but every item label is
   empty. BuildMenu (compat/portable/display.c:314) reads
   it->SelectFill->IText, but MIInit/SubInit (menu.c:50-52) put the
   IntuiText* in ItemFill and leave SelectFill NULL. SelectFill is the
   selected-state text, not the label.

Fix both in compat/ only, no src/ change. For (1) the portable layer needs
a quit path src/ actually takes: either a decoration + close box that posts
CLOSEWINDOW and a PListen-visible stop, or handle Alt+F4/WM_CLOSE so the
loop ends. Determine which by reading pane.c:276-290 and :405-415 before
choosing; do not guess. For (2) read ItemFill when SelectFill is NULL.

Verify: hostcheck still 1 failure (packerf.c PackRow), dpaint.exe runs,
quits on the chosen gesture, menu items show labels. Paste the commands and
output. Stop after both fixes for review.

Then continue with STEP8-REVIEW.md question 3 (3-source minterms).

---

## Notes for the next session (delete when done)

- Build recipe is in PLAN.md step 8 / the step 7 notes. The packerf.c
  failure needs -Ibuild/s5 BEFORE -Isrc, and build/s5/iff/packer.h must be
  compat/iff/packer.h with PackRow's return type fixed to LONG.
- objcopy --redefine-sym main=SrcMain on a COPY of prism.o, never in src/.
- gdb hides the standalone crashes (timing); a SEH filter in main.c that
  prints ExceptionAddress is the reliable way to get a fault address. The
  image base is 0x140000000 and ASLR is stable per run.
- The message pool leak (STEP8-REVIEW.md question 1) is still open and is
  the real blocker for usability. It is src/'s (pane.c:176 ClearPushB is
  commented out) and needs a decision, not a guess.