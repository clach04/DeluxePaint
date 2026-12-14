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
 *  3. Step 8. The palette wrappers below are real (store in
 *     display.c). Flood was a no-op here until step 8 made
 *     ReadPixel/WritePixel real; it is now implemented below.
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

/* Flood: Amiga boundary/area fill on the portable RastPort.
 * mode 1 (PFloodBndry, src/pgraph.c): fill with FgPen every pixel
 * reachable from (x,y) without crossing BgPen; mode 0: fill the
 * seed-colour region. Span-stack scanline fill via ReadPixel/
 * WritePixel (real since step 8, hence no longer a stub).
 * Pixels already painted FgPen count as done, which terminates
 * the walk; a seed already FgPen or on the boundary is a no-op.
 * Clipped to the bitmap. No caller passes mode 1 today
 * (mFillArea(YES) is dead, IM_fill uses FillArea) - implemented
 * so the seam is honest if wired. */
struct FloodSpan { WORD xl, xr, y; };
#define FLOOD_STACK 4096
static int FloodFillable(struct RastPort *rp, WORD mode, WORD seedcol,
                         WORD px, WORD py) {
    WORD c = ReadPixel(rp, px, py);
    if (mode == 1) return c != rp->BgPen && c != rp->FgPen;
    return c == seedcol;
}
void Flood(struct RastPort *rp, WORD mode, WORD x, WORD y) {
    static struct FloodSpan stack[FLOOD_STACK];
    WORD w, h;
    int top;
    WORD seedcol;
    if (rp == NULL || rp->BitMap == NULL) return;
    w = (WORD)(rp->BitMap->BytesPerRow * 8);
    h = rp->BitMap->Rows;
    if (x >= w || y >= h) return;
    seedcol = ReadPixel(rp, x, y);
    if (!FloodFillable(rp, mode, seedcol, x, y)) return;
    top = 0;
    stack[top].xl = stack[top].xr = x;
    stack[top].y = y;
    top++;
    while (top > 0) {
        struct FloodSpan s = stack[--top];
        int xl = s.xl, xr = s.xr, yy = s.y;
        int dir;
        while (xl > 0 && FloodFillable(rp, mode, seedcol, (WORD)(xl - 1), (WORD)yy))
            xl--;
        while (xr + 1 < w && FloodFillable(rp, mode, seedcol, (WORD)(xr + 1), (WORD)yy))
            xr++;
        {
            int px;
            for (px = xl; px <= xr; px++)
                WritePixel(rp, (WORD)px, (WORD)yy);
        }
        for (dir = -1; dir <= 1; dir += 2) {
            int ny = yy + dir;
            int px = xl;
            if (ny < 0 || ny >= h) continue;
            while (px <= xr) {
                if (FloodFillable(rp, mode, seedcol, (WORD)px, (WORD)ny)) {
                    int sx = px;
                    struct FloodSpan ns;
                    while (px <= xr
                           && FloodFillable(rp, mode, seedcol, (WORD)px, (WORD)ny))
                        px++;
                    ns.xl = (WORD)sx; ns.xr = (WORD)(px - 1); ns.y = (WORD)ny;
                    if (top < FLOOD_STACK) stack[top++] = ns;
                } else px++;
            }
        }
    }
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
    /* Record the flags: PortablePostEvent (input.c) drops any class
     * not in IDCMPFlags, and the requesters rely on ModifyIDCMP to
     * subscribe to GADGETUP before Request() posts its cancel/event
     * (fnreq.c:734 / symreq.c). As a no-op this dropped the stub
     * cancels at post time, so ReqListen looped on its 40s timer
     * forever and swallowed the next MENUPICK (Quit after Load,
     * measured; MENUPICK id 0/1/2-class hangs share this cause). */
    struct Window *w = (struct Window *)window;
    if (w != NULL) w->IDCMPFlags = (UWORD)flags;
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