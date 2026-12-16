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
/* osapi.h renames Text -> AmigaText for windows.h's sake, but gfx.c
 * defines plain Text and gfx.h (included below) would then declare
 * AmigaText here: undefined reference (hash:edfc454c, RefreshGadgets
 * gadget text). Nothing above this line in any header needs the
 * rename, and no other TU is affected: undefine before gfx.h. */
#undef Text
/* commdlg.h after osapi.h (WIN32_LEAN_AND_MEAN drops it): the file
 * dialog seam below needs OPENFILENAMEA/GetOpenFileNameA. File-local
 * include, same precedent as display.c's Win32 timer declarations:
 * no portable header changes, hostcheck never sees windows.h. */
#include <commdlg.h>
#include <stdio.h>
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

/* Gadgets. Registration is real since hash:edfc454c: the palette
 * dialog's OK/Cancel/sliders/colors are Intuition gadgets, and
 * display.c hit-tests clicks against this list to synthesize
 * GADGETDOWN/GADGETUP. As a no-op the dialog could never be
 * clicked (measured). Rendering is RefreshGadgets below; src/'s
 * own direct draws (ticks, borders) complement it. Returns the
 * gadget, as Amiga AddGadget does on success. */
void *AddGadget(void *window, void *gadget, LONG position) {
    (void)position;   /* every src/ caller passes -1 (append) */
    PortableAddGadget(window, gadget);
    return gadget;
}

/* Intuition gadget rendering (hash:edfc454c). Was a no-op stub:
 * gadget text labels (OK/CANCEL/...), color-chip fills and prop
 * knobs never drew, leaving bordered empty boxes (user report).
 * Renders each gadget from `gadgets` to list end, palette shapes:
 *  - BOOLGADGET image: DrawImage at gadget+image offsets; an image
 *    with no ImageData is the color-chip idiom (PlaneOnOff = pen
 *    index) -> solid RectFill in that pen.
 *  - BOOLGADGET text: GadgetText chain, centered in the box when
 *    Width==0 (InitGText), pens from the IntuiText, JAM as given.
 *  - PROPGADGET: knob image positioned by VertPot/HorizPot along
 *    the track (pot 0 = top/left), pen 0 diamond on the track.
 * Rp pens/mode are preserved across the call, as Intuition does. */
void RefreshGadgets(void *gadgets, void *window, void *requester) {
    struct Window *w = (struct Window *)window;
    struct Gadget *g = (struct Gadget *)gadgets;
    struct RastPort *rp;
    WORD saveFg, saveBg;
    UBYTE saveMode;
    (void)requester;
    if (w == NULL || g == NULL) return;
    rp = (struct RastPort *)w->RPort;
    if (rp == NULL || rp->BitMap == NULL) return;
    saveFg = rp->FgPen; saveBg = rp->BgPen; saveMode = rp->DrawMode;
    for (; g != NULL; g = g->NextGadget) {
        if (g->GadgetType == PROPGADGET) {
            struct Image *im = (struct Image *)g->GadgetRender;
            struct PropInfo *pi = (struct PropInfo *)g->SpecialInfo;
            WORD kw, kh, kx, ky;
            if (im == NULL) continue;
            kw = im->Width; kh = im->Height;
            kx = (WORD)(g->LeftEdge + ((g->Width - kw) > 0 ? (g->Width - kw) / 2 : 0));
            ky = (WORD)(g->TopEdge + ((g->Height - kh) > 0 ? (g->Height - kh) / 2 : 0));
            if (pi != NULL && (pi->Flags & FREEVERT) && g->Height > kh)
                ky = (WORD)(g->TopEdge +
                     (WORD)(((LONG)pi->VertPot * (g->Height - kh)) / 0xffffL));
            if (pi != NULL && (pi->Flags & FREEHORIZ) && g->Width > kw)
                kx = (WORD)(g->LeftEdge +
                     (WORD)(((LONG)pi->HorizPot * (g->Width - kw)) / 0xffffL));
            SetAPen(rp, 0);
            SetDrMd(rp, JAM1);
            DrawImage(rp, im, kx, ky);
        } else {
            struct Image *im = (struct Image *)g->GadgetRender;
            if (im != NULL) {
                WORD ix = (WORD)(g->LeftEdge + im->LeftEdge);
                WORD iy = (WORD)(g->TopEdge + im->TopEdge);
                if (im->ImageData == NULL) {
                    /* color chip: solid pen fill (see header) */
                    SetAPen(rp, im->PlaneOnOff);
                    SetDrMd(rp, JAM1);
                    RectFill(rp, ix, iy,
                             (WORD)(ix + im->Width - 1),
                             (WORD)(iy + im->Height - 1));
                } else {
                    WORD saveFg2 = rp->FgPen;
                    DrawImage(rp, im, ix, iy);
                    SetAPen(rp, saveFg2);
                }
            }
            if (g->GadgetText != NULL) {
                struct IntuiText *t = (struct IntuiText *)g->GadgetText;
                for (; t != NULL; t = t->NextText) {
                    WORD len, tw, tx =
                        (WORD)(g->LeftEdge + t->LeftEdge);
                    WORD ty = (WORD)(g->TopEdge + t->TopEdge + 6);
                    if (t->IText == NULL) continue;
                    len = (WORD)strlen(t->IText);
                    tw = TextLength(rp, t->IText, len);
                    if (t->Width == 0 && g->Width > tw)
                        tx = (WORD)(g->LeftEdge + (g->Width - tw) / 2 + t->LeftEdge);
                    SetAPen(rp, t->FrontPen);
                    SetBPen(rp, t->BackPen);
                    SetDrMd(rp, t->DrawMode);
                    Move(rp, tx, ty);
                    Text(rp, t->IText, len);
                }
            }
        }
    }
    SetAPen(rp, saveFg);
    SetBPen(rp, saveBg);
    SetDrMd(rp, saveMode);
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
static struct Gadget gOkGadgetFN;

/* File dialog seam (hash:68a4a54d). The FN requester
 * (src/fnreq.c FN_Request) shows drawer+file StringInfos and waits in
 * ReqListen for GADGETUP 11 (FN_GOTNAME) / 10 (FN_CANCEL). A real
 * Intuition requester is a v1 cut, so instead: when the requester
 * carries FN gadget id 11, put up the Win32 file dialog seeded from
 * the StringInfo buffers, write the choice back into them, and post
 * GOTNAME; on cancel post CANCEL exactly as the old stub did. The
 * SYM requester (symreq.c, ids 10..14, no 11) keeps the auto-cancel:
 * symmetry options have no Win32 equivalent yet.
 *
 * Buffer reality: picpath/picname are 31-byte Amiga buffers
 * (src/prism.c:168). Basenames fit (30 chars); directories often do
 * not. On a long absolute dir, store a cwd-relative path when that
 * fits in 30 chars (the common case: dialog opened in cwd subtree),
 * else store just "." and the combined name MakePicName builds will
 * not resolve -- logged, never overflowed. src/ is unchanged; the
 * Amiga build never runs this file. Dialog title comes from the
 * requester's ReqText chain is overkill: FN proves Load vs Save via
 * which DoPicFnReq verb the caller passed, not visible here, so the
 * dialog uses a generic title; filter covers ILBM/PIC/pictures. */
static struct StringInfo *FnStringInfo(struct Requester *rq, UWORD gid) {
    struct Gadget *g;
    if (rq == NULL) return NULL;
    for (g = rq->ReqGadget; g != NULL; g = g->NextGadget)
        if (g->GadgetID == gid) return (struct StringInfo *)g->SpecialInfo;
    return NULL;
}

static int FnRequesterHas(struct Requester *rq, UWORD gid) {
    struct Gadget *g;
    if (rq == NULL) return 0;
    for (g = rq->ReqGadget; g != NULL; g = g->NextGadget)
        if (g->GadgetID == gid) return 1;
    return 0;
}

/* Path separator translation at the dialog seam. The common dialog
 * rejects a typed forward-slash path ("The file name is not valid",
 * user report 2026-12-14) even though Win32 file APIs accept both.
 * And src joins drawer+name with '/' (ConcatPath, prism.c:302),
 * which those same APIs accept -- so: normalize the dialog result
 * to backslashes for split/cwd math, and normalize the seed dir
 * the same way. Stored drawer keeps whatever separators the
 * relative path had; Open/Lock downstream take '/' fine. */
static void FnWinPath(char *p) {
    for (; p != NULL && *p; p++) if (*p == '/') *p = '\\';
}

/* Copy src into StringInfo buffer capped at MaxChars-1, NUL-terminated.
 * Returns TRUE if src fit whole. Never writes past the buffer. */
static BOOL FnCopyBuf(UBYTE *dst, WORD maxChars, const char *src) {
    size_t n;
    if (dst == NULL || maxChars < 1) return FALSE;
    n = strlen(src);
    if (n >= (size_t)maxChars) {
        memcpy(dst, src, (size_t)maxChars - 1);
        dst[maxChars - 1] = 0;
        return FALSE;
    }
    memcpy(dst, src, n + 1);
    return TRUE;
}

/* Dialog trace to a cwd file: stderr is invisible when the app is
 * launched from Explorer (the normal case), and pick-failure reports
 * ("dialog OK, nothing loads", hash:68a4a54d) need the actual
 * seed/result/buffer values. Append-only, one line per event. */
static void FnLog(const char *what, const char *a, const char *b) {
    FILE *f = fopen("dialog.log", "a");
    if (f == NULL) return;
    fprintf(f, "%s a='%s' b='%s'\n", what,
            a ? a : "(null)", b ? b : "(null)");
    fclose(f);
}

LONG Request(void *requester, void *window) {
    struct Requester *rq = (struct Requester *)requester;
    struct Window *w = (struct Window *)window;
    (void)requester;
    if (w == NULL || w->UserPort == NULL) return FALSE;
    if (FnRequesterHas(rq, 11)) {   /* FN_GOTNAME: file requester */
        struct StringInfo *drawer = FnStringInfo(rq, 13); /* FN_DRAWER */
        struct StringInfo *file = FnStringInfo(rq, 12);   /* FN_FILE */
        char dirbuf[MAX_PATH] = "";
        char filebuf[MAX_PATH] = "";
        char pathbuf[MAX_PATH] = "";
        char titlebuf[64] = "Open / Save Picture";
        OPENFILENAMEA ofn;
        HWND hwnd = (HWND)PortableHwnd(w);
        BOOL ok;
        /* Seed: drawer may be "", ".", a short Amiga name or a
         * relative path. Absolute seed dir if it exists; the file
         * field gets the current name. Title stays generic:
         * rq->ReqText points at fn_text[2] (a field label, "File:"),
         * not the Load/Save verb node fn_text[0], which the
         * Requester struct cannot reach (measured: dialog titled
         * "File:"). */
        (void)rq;
        if (drawer != NULL && drawer->Buffer != NULL)
            strncpy(dirbuf, (const char *)drawer->Buffer, sizeof(dirbuf) - 1);
        if (file != NULL && file->Buffer != NULL)
            strncpy(filebuf, (const char *)file->Buffer, sizeof(filebuf) - 1);
        FnWinPath(dirbuf);
        memset(&ofn, 0, sizeof(ofn));
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = hwnd;
        ofn.lpstrTitle = titlebuf;
        ofn.lpstrFilter =
            "Pictures (*.ilbm;*.iff;*.pic;*.bmp;*.png)\0*.ilbm;*.iff;*.pic;*.bmp;*.png\0"
            "All files (*.*)\0*.*\0";
        ofn.nFilterIndex = 1;
        /* lpstrInitialDir only when the seed names a real directory;
         * "" (initial project state) means start in cwd. */
        if (dirbuf[0] != 0 && GetFileAttributesA(dirbuf) & FILE_ATTRIBUTE_DIRECTORY)
            ofn.lpstrInitialDir = dirbuf;
        /* Open-vs-save verb is not in the requester (caller knows);
         * OFN_FILEMUSTEXIST would block Save-As new names, so a plain
         * open dialog serves both: Load picks existing, Save-As types
         * a new name and confirms. Overwrite prompt is ours: src
         * SaveCurPic already backs up to backup.pic. */
        ofn.Flags = OFN_HIDEREADONLY | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
        ofn.lpstrFile = pathbuf;
        pathbuf[0] = 0;
        if (filebuf[0] != 0) strncpy(pathbuf, filebuf, sizeof(pathbuf) - 1);
        ofn.nMaxFile = sizeof(pathbuf);
        FnLog("Request: FN dialog showing", dirbuf, filebuf);
        ok = GetOpenFileNameA(&ofn);
        if (!ok) {
            char errbuf[32];
            sprintf(errbuf, "err=%ld", (long)CommDlgExtendedError());
            FnLog("Request: FN dialog cancel", errbuf, pathbuf);
            fprintf(stderr, "Request: FN dialog cancel/err=%ld\n",
                    (long)CommDlgExtendedError());
            memset(&gCancelGadgetFN, 0, sizeof(gCancelGadgetFN));
            gCancelGadgetFN.GadgetID = 10;   /* FN_CANCEL */
            PortablePostEvent(w, GADGETUP, 0, 0, &gCancelGadgetFN,
                              w->MouseX, w->MouseY);
            return FALSE;
        }
        /* Split full path -> dir (cwd-relative if that fits) + name.
         * Normalize separators first: typed paths may carry '/'. */
        FnWinPath(pathbuf);
        {
            char *slash = strrchr(pathbuf, '\\');
            const char *name = pathbuf;
            char rel[MAX_PATH] = "";
            if (slash != NULL) {
                size_t dn = (size_t)(slash - pathbuf);
                char cwd[MAX_PATH] = "";
                name = slash + 1;
                if (dn < sizeof(rel)) { memcpy(rel, pathbuf, dn); rel[dn] = 0; }
                if (GetCurrentDirectoryA(sizeof(cwd), cwd) &&
                    rel[0] != 0 && _strnicmp(rel, cwd, strlen(cwd)) == 0) {
                    const char *rest = rel + strlen(cwd);
                    while (*rest == '\\' || *rest == '/') rest++;
                    if (*rest) strncpy(rel, rest, sizeof(rel) - 1);
                    else strcpy(rel, ".");
                }
            }
            if (file != NULL)
                FnCopyBuf(file->Buffer, file->MaxChars, name);
            if (drawer != NULL) {
                if (!FnCopyBuf(drawer->Buffer, drawer->MaxChars, rel)) {
                    /* Too long even relative: fall back to "." (the
                     * combined path then will not resolve -- logged
                     * rather than overflowed; see header comment). */
                    fprintf(stderr,
                        "Request: drawer too long for 31-byte buffer, "
                        "using '.': %s\n", rel);
                    FnCopyBuf(drawer->Buffer, drawer->MaxChars, ".");
                }
            }
        }
        FnLog("Request: FN dialog OK", pathbuf,
              file != NULL && file->Buffer != NULL ?
                  (const char *)file->Buffer : "(null)");
        fprintf(stderr, "Request: FN dialog OK dir='%s' file='%s'\n",
                drawer != NULL && drawer->Buffer != NULL ?
                    (const char *)drawer->Buffer : "(null)",
                file != NULL && file->Buffer != NULL ?
                    (const char *)file->Buffer : "(null)");
        memset(&gOkGadgetFN, 0, sizeof(gOkGadgetFN));
        gOkGadgetFN.GadgetID = 11;   /* FN_GOTNAME */
        PortablePostEvent(w, GADGETUP, 0, 0, &gOkGadgetFN,
                          w->MouseX, w->MouseY);
        return FALSE;
    }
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