#ifndef PORTABLE_BLITTER_H
#define PORTABLE_BLITTER_H
/* Portable layer, step 8: the Amiga blitter.
 *
 * src/blitops.c:23 does
 *
 *     BlitterRegs *ar = (BlitterRegs *)0xDFF040;
 *
 * and 65 `ar->field = value` writes in blitops.c and maskblit.c are the
 * whole of src/'s drawing. On the host 0xDFF040 is unmapped, so the first
 * horizontal line faults.
 *
 * The seam is that `ar` is a C FUNCTION, not a pointer:
 *
 *     BlitterRegs *ar() { return PortableBlitter(); }
 *
 * Every `ar->field` in src/ is then the call `ar()` followed by the field
 * access, which C has always allowed and which needs no change to any of
 * the 65 sites. src/blitops.c:23 is the only line that changes, under
 * PORTABLE_HOST, and the Amiga build keeps the pointer.
 *
 * A function is used rather than a pointer to a register file because a
 * plain C pointer cannot intercept the store to `bltsize` -- the register
 * that starts the blit on the Amiga. With a function, `ar->bltsize = n`
 * is an ordinary call to this file, and the blit runs at exactly the
 * point the hardware would have started it. C++ has operator
 * overloading for this; C has functions.
 *
 * Why a blitter at all, rather than a software HLineBlt/RectFill in
 * gfx.c: src/ drives the blitter itself, with per-plane loops, minterms
 * and three-source minterms for the smear and blend tools. A second
 * drawing path would leave those 65 writes with nothing to do and two
 * engines to keep in step. One engine, entered the way the hardware is
 * entered, keeps src/ the only authority on what is drawn.
 *
 * This header must stay free of Win32 types: hostcheck force-includes
 * amiga-stubs.h into every src/ file and does not include windows.h. It
 * must also stay free of BlitterRegs: the type is src/'s
 * (src/prism.h:385), and a portable header that named it would be a
 * second definition of it in every file that includes both. The
 * declaration below is the K&R empty-parameter form for that reason, and
 * src/blitops.c's K&R definition of `ar` is compatible with it.
 *
 * The single definition of `ar` stays in src/blitops.c. A second one
 * here would be the duplicate-symbol class of defect the S4 bring-up
 * hit. */
#include <exec/types.h>

/* Portable only. Not Amiga names; src/ never calls these.
 *
 * PortableBlitter returns the register file `ar()` hands to src/. The
 * fields src/ writes are the Amiga's, in the Amiga's order, and the file
 * is a plain memory block: see blitter.c for the layout and why it is
 * built there rather than declared here. */
void *PortableBlitter(void);

/* PortableBlitQueue runs the pending blit, if any. WaitBlit calls it,
 * which is what src/ already does before it reuses the registers and
 * after a blit. A blit whose minterm or channel set is not implemented
 * is reported once on stderr and draws nothing; it is never silently
 * clamped, because src/ would believe the smear or the blend happened. */
void PortableBlitQueue(void);

/* PortableBlitSetDepth tells the blitter how many planes the
 * destination has. src/ cannot: HLineBlt reads dbm->Depth, but BltABCD
 * and MaskBlit are handed bare PLANEPTRs and never a BitMap, so on the
 * Amiga the depth comes from the caller's own loop. portable/main.c sets
 * it once from the screen. */
void PortableBlitSetDepth(UBYTE depth);

#endif