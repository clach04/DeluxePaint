/* Portable layer: the v1 cut stubs and the calls the drop never defined.
 *
 * Every function here is called from src/ and has no portable
 * implementation yet. They are grouped by the reason, and the reason is
 * always one of three:
 *
 *  1. A confirmed v1 cut. The feature is absent, so the call returns
 *     failure or does nothing, and the caller's own error path runs.
 *     src/ is unchanged and still compiles; it just never gets the
 *     feature. PLAN.md "v1 cuts" lists them.
 *  2. A call the source drop never defined and the NDK has no
 *     equivalent for (docs/audit/amiga-api-gaps.md class C). BNDRYOFF is
 *     the one; the menu macros are in portable/display.h because they
 *     are macros, not functions.
 *  3. Step 8. Flood and the palette are here, but a no-op Flood is
 *     indistinguishable from a broken one until something draws, so they
 *     are flagged rather than pretended at.
 *
 * A stub that returns success would be worse than no stub: src/ would
 * believe the palette changed, or that the requester was answered, and
 * carry on with state that never happened. So the ones that can fail do.
 *
 * No Win32 type appears in any portable header: hostcheck force-includes
 * amiga-stubs.h into every src/ file without windows.h. This file does
 * include portable/osapi.h, because it is a .c and not a header. */
#include "portable/osapi.h"
#include <assert.h>
#include <string.h>
#include <exec/types.h>
#include <amiga-stubs.h>
#include "portable/gfx.h"
#include "portable/display.h"
#include "portable/input.h"

/* ---- 2. never defined in the drop ---- */

/* BNDRYOFF turned off the layers boundary, which on the Amiga stopped
 * the layer manager from clipping the RastPort. The portable RastPort is
 * a plain memory surface with no layers, so there is no boundary to turn
 * off and nothing to restore. src/pgraph.c:281 and src/prism.c:251 call
 * it around a region of drawing that must not be clipped; with no layers
 * the drawing is unclipped anyway, which is the behaviour the call asks
 * for. */
void BNDRYOFF(struct RastPort *rp) {
    (void)rp;
}

/* ---- 3. step 8, flagged ---- */

/* Flood fills a region bounded by a colour. It needs the real
 * WritePixel/ReadPixel that step 8 makes, so it is a no-op here.
 *
 * This is the one stub that is not honest on its own: PFloodBndry
 * (src/pgraph.c:311) is how the flood tool paints, and a no-op means the
 * tool silently does nothing. That is the same shape as the rest of the
 * v1 cuts, but it is a drawing feature rather than a UI one, so it is
 * called out instead of being left to be discovered. */
void Flood(struct RastPort *rp, WORD mode, WORD x, WORD y) {
    (void)rp;
    (void)mode;
    (void)x;
    (void)y;
}

/* The palette store lives in display.c (its only reader, and the
 * portable test links include display.c without cuts.c). These keep
 * the Amiga names src/ calls; GetRGB4 returns the stored entry:
 * palette.c:1205 saves it and ccycle.c:132 feeds it back into
 * SetRGB4. The old no-op returned 0 for every index, blacking every
 * saved colour. */
WORD PortablePaletteEntry(int index);
int PortablePaletteCount(void);
void PortablePaletteSet(int index, WORD color);
void PortablePaletteLoad(const WORD *colors, int count);

void SetRGB4(void *vp, LONG index, UWORD r, UWORD g, UWORD b) {
    (void)vp;
    if (index < 0 || index >= 32) return;
    PortablePaletteSet((int)index, (WORD)(((r & 15) << 8) | ((g & 15) << 4) | (b & 15)));
}

LONG GetRGB4(void *cm, LONG index) {
    (void)cm;
    if (index < 0 || index >= 32) return 0;
    return (LONG)(WORD)PortablePaletteEntry((int)index);
}

void LoadRGB4(void *vp, const WORD *colors, LONG count) {
    (void)vp;
    if (colors == NULL || count <= 0) return;
    if (count > 32) count = 32;
    PortablePaletteLoad(colors, (int)count);
}

/* ---- 1. v1 cuts: Intuition ---- */

/* Gadgets. The requester and Workbench paths are cut, and the gadget
 * lists they build are never shown, so adding and refreshing them is
 * bookkeeping with no visible effect. AddGadget returns the gadget it was
 * given, which is what the Amiga does on success, so the callers that
 * chain gadgets keep a sane list. */
void *AddGadget(void *window, void *gadget, LONG position) {
    (void)window; (void)position;
    return gadget;
}

void RefreshGadgets(void *gadgets, void *window, void *requester) {
    (void)gadgets; (void)window; (void)requester;
}

void ModifyIDCMP(void *window, LONG flags) {
    (void)window; (void)flags;
}

/* Requesters. AutoRequest and Request both mean "put up a requester and
 * wait", and v1 has no requester, so they report failure: src/ treats a
 * FALSE return as the user cancelling, which is the closest thing to the
 * truth when nothing was shown. */
LONG AutoRequest(void *window, const void *body, const void *gadget,
                 const void *ok, LONG flags) {
    (void)window; (void)body; (void)gadget; (void)ok; (void)flags;
    return FALSE;
}

/* Request alone cannot report the cut as failure: both callers
 * (fnreq.c:776 FN_Request, symreq.c:327 SymRequest) ignore the return
 * and enter ReqListen, whose handler exits only on a GADGETUP cancel.
 * With no real requester UI nothing ever posts one, so ReqListen loops
 * on its 40s timer forever and WM_CLOSE/Quit are swallowed (measured:
 * ids 0,1,2,32 hung; process responsive to WM_NULL but never returned
 * to PListen).
 *
 * So Request queues the cancel itself: a GADGETUP carrying a stand-in
 * Gadget whose GadgetID is the caller's cancel id. FN cancels on 10
 * (fnreq.c FN_CANCEL), Sym on 12 (symreq.c SYM_CANCEL) and ignores 10,
 * so both ids are posted in order; whichever handler is running ends
 * the loop, and any leftover reaches PListen, whose DoMessage has no
 * GADGETUP case and simply replies it. The Amiga build never runs this
 * file. */
/* One Gadget per id, never one struct rewritten: both messages are
 * queued before ReqListen reads either, and IAddress points at the
 * struct, so rewriting GadgetID for the second post would make the
 * first message read 12 as well - FN would ignore it and loop. */
static struct Gadget gCancelGadgetFN;
static struct Gadget gCancelGadgetSym;

LONG Request(void *requester, void *window) {
    struct Window *w = (struct Window *)window;
    (void)requester;
    if (w == NULL || w->UserPort == NULL) return FALSE;
    memset(&gCancelGadgetFN, 0, sizeof(gCancelGadgetFN));
    gCancelGadgetFN.GadgetID = 10;   /* FN_CANCEL  (src/fnreq.c)  */
    PortablePostEvent(w, GADGETUP, 0, 0, &gCancelGadgetFN,
                      w->MouseX, w->MouseY);
    memset(&gCancelGadgetSym, 0, sizeof(gCancelGadgetSym));
    gCancelGadgetSym.GadgetID = 12;  /* SYM_CANCEL (src/symreq.c) */
    PortablePostEvent(w, GADGETUP, 0, 0, &gCancelGadgetSym,
                      w->MouseX, w->MouseY);
    return FALSE;
}

void InitRequester(void *requester) {
    (void)requester;
}

/* GetPrefs reads a preference into a buffer. fnreq.c:738 asks for the
 * font height, and the answer it needs is the topaz 8 the sources
 * assume. Writing 8 through the pointer is the one stub here that fills
 * a value rather than ignoring the call, because the caller uses it
 * immediately and a zero would make the requester one pixel tall. */
LONG GetPrefs(void *buffer, LONG size) {
    if (buffer != NULL && size >= (LONG)sizeof(UWORD))
        *(UWORD *)buffer = 8;
    return 0;
}

/* Workbench. v1 does not start from Workbench, so there is no Workbench
 * message and no Workbench to close. OpenWorkBench returns FALSE, which
 * src/dpinit.c:90 reads as "not under Workbench" -- the path v1 wants.
 * WBenchMsg stays NULL, which is what src/ checks before dereferencing
 * it (dpinit.c:174 is inside `if (WBenchMsg != NULL)`). */
LONG OpenWorkBench(void) { return FALSE; }

LONG CloseWorkBench(void) { return FALSE; }

struct WBStartup *WBenchMsg = NULL;

/* Disk objects. makeicon.c:226 writes a Workbench icon; v1 has no
 * Workbench, so the write fails and the caller reports it. */
LONG PutDiskObject(const char *name, void *diskObject) {
    (void)name; (void)diskObject;
    return FALSE;
}

/* Beam sync. WaitTOF waits for the vertical blank. The display is a
 * DIB blitted on invalidate, not a beam, so there is nothing to wait for
 * and returning immediately is correct: the callers use it to pace
 * animation, and pacing a 1bpp DIB at whatever rate the blit takes is
 * the v1 behaviour. */
void WaitTOF(void) {
}