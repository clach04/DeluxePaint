/* Portable layer, seam S3: display. Host implementation.
 * One Win32 window per struct Window. The struct Screen owns a 1bpp
 * DIB section, top-down, so Amiga plane row 0 is the top row. Menu
 * bars are built from the Amiga struct Menu / MenuItem trees.
 *
 * Everything src/ calls keeps its Amiga name. PortableInit and the
 * other Portable* helpers are portable-only and are never called from
 * src/. compat/portable/osapi.h comes first: it pulls in windows.h
 * under WIN32_LEAN_AND_MEAN and renames the eight Win32 calls that
 * collide with Amiga ones. portable/display.h follows, so it declares
 * the Amiga prototypes. */
#include "portable/osapi.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "portable/display.h"

struct PortableScreen {
    HBITMAP dib;     /* 8bpp, 640x400, top-down; pen index per byte */
    UBYTE  *bits;    /* the DIB section, allocated by GDI */
    UBYTE  *rowbuf;  /* one scanline, plane bits expanded to bytes */
    HPALETTE hpal;   /* pens 0..255, 0 and 1 pinned black/white */
    LOGPALETTE *pal; /* backing store for hpal */
    WORD    width;
    WORD    height;
};

struct PortableWindow {
    HWND hwnd;
    HMENU menu;
};

static HINSTANCE gInst;
static const char *gClass = "DeluxePaintPortable";
static BOOL  gDone = FALSE;
static WORD  gMenuPick = 0xffff;
static int   gScreens = 0;
static int   gWindows = 0;

/* Trace to stderr, off unless the harness or a build flag asks for it.
 * A modal dialog would be indistinguishable from the hang it is meant
 * to diagnose, so this never blocks. */
#ifdef DISPLAY_TEST_TRACE
#define TRACE(...) do { fprintf(stderr, __VA_ARGS__); fflush(stderr); } while (0)
#else
#define TRACE(...) do { } while (0)
#endif

/* ---- window class ---- */

static void PresentWindow(struct Window *w) {
    struct PortableWindow *pw;
    struct PortableScreen *ps;
    struct RastPort *rp;
    struct BitMap *bm;
    HDC dc, mem;
    HBITMAP old;
    HPALETTE hp;
    RECT rc;
    WORD x, y;
    assert(w != NULL);
    pw = w->portable;
    assert(pw != NULL);
    if (w->WScreen == NULL) return;
    ps = w->WScreen->portable;
    assert(ps != NULL);
    if (ps->dib == NULL) return;

    /* Expand plane 0 of the window's RastPort into the 8bpp DIB, one
     * scanline at a time. The plane is copied verbatim: Amiga plane row
     * 0 is the BOTTOM row and the DIB here is bottom-up too (positive
     * biHeight), so row N maps to row N and there is no flip anywhere.
     * Two earlier versions disagreed about this: one flipped in the
     * harness, one in the present path, and both produced a pattern
     * mirrored vertically. The DIB is the thing that changed, so the
     * flip is gone rather than moved. */
    /* RPort holds a RastPort* in a Layer slot; see the comment above
     * OpenWindow. Going through ->rp would read the RastPort's first
     * field (BitMap) as if it were a Layer. */
    rp = (struct RastPort *)w->RPort;
    assert(rp != NULL);
    bm = rp->BitMap;
    assert(bm != NULL && bm->Planes != NULL && bm->Planes[0] != NULL);
    for (y = 0; y < ps->height; y++) {
        const UBYTE *src = bm->Planes[0] +
                           (ULONG)y * bm->BytesPerRow;
        UBYTE *dst = ps->rowbuf;
        for (x = 0; x < ps->width; x++)
            *dst++ = (src[x >> 3] & (0x80 >> (x & 7))) ? 1 : 0;
        memcpy(ps->bits + (ULONG)y * ps->width, ps->rowbuf, (size_t)ps->width);
    }

    dc = GetDC(pw->hwnd);
    assert(dc != NULL);
    mem = CreateCompatibleDC(dc);
    assert(mem != NULL);
    old = (HBITMAP)SelectObject(mem, ps->dib);
    hp = SelectPalette(mem, ps->hpal, FALSE);
    RealizePalette(mem);
    GetClientRect(pw->hwnd, &rc);
    BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    if (hp != NULL) SelectPalette(mem, hp, FALSE);
    SelectObject(mem, old);
    DeleteDC(mem);
    ReleaseDC(pw->hwnd, dc);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    struct Window *w = (struct Window *)GetWindowLongPtr(hwnd, GWLP_USERDATA);
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;   /* the DIB covers the client area */
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        if (w != NULL) PresentWindow(w);
        EndPaint(hwnd, &ps);
        return 0;
        }
    case WM_COMMAND:
        /* The id is (menunum << 8) | itemindex; see BuildMenu. */
        gMenuPick = (WORD)LOWORD(wp);
        return 0;
    case WM_DESTROY:
        /* Closing the last window is how src/ ends: CloseWindow in
         * src/dpinit.c:338 is followed by exit(). */
        if (w != NULL) w->portable = NULL;
        gDone = TRUE;
        return 0;
    default:
        return DefWindowProc(hwnd, msg, wp, lp);
    }
}

static void EnsureClass(void) {
    WNDCLASSA wc;
    if (GetClassInfo(gInst, gClass, &wc)) return;
    memset(&wc, 0, sizeof(wc));
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = gInst;
    wc.lpszClassName = gClass;
    /* Without a background brush the client area is never erased and
     * whatever was on screen underneath shows through. The DIB covers
     * the client area, so black is only a fallback. GetStockBrush is
     * in wingdi.h, which WIN32_LEAN_AND_MEAN drops, so it is declared
     * here rather than widening osapi.h. */
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    assert(RegisterClass(&wc) != 0);
}

/* ---- screen ---- */

struct Screen *OpenScreen(struct NewScreen *ns) {
    struct Screen *s;
    struct PortableScreen *ps;
    struct RastPort *rp;
    struct Layer *bar;
    BITMAPINFOHEADER bi;
    HDC dc;
    WORD w, h;
    int i;
    void *bits = NULL;

    assert(ns != NULL);
    EnsureClass();
    w = ns->Width  > 0 ? ns->Width  : (WORD)640;
    h = ns->Height > 0 ? ns->Height : (WORD)400;

    s  = (struct Screen *)AllocMem(sizeof(*s), MEMF_CLEAR);
    ps = (struct PortableScreen *)AllocMem(sizeof(*ps), MEMF_CLEAR);
    assert(s != NULL && ps != NULL);
    s->portable = ps;
    gScreens++;

    s->LeftEdge = ns->LeftEdge;
    s->TopEdge  = ns->TopEdge;
    s->Width    = w;
    s->Height   = h;

    /* 8bpp, BOTTOM-UP (positive biHeight), one byte per pixel holding a
     * palette index. The Amiga plane is 1bpp and stays that way in
     * memory; the expansion happens per scanline in PresentWindow. An
     * 8bpp DIB takes a palette, which a 1bpp one does not on this host,
     * and that is the whole reason for the conversion. Bottom-up so
     * that plane row 0, the Amiga bottom row, is also row 0 here and no
     * flip is needed anywhere. */
    memset(&bi, 0, sizeof(bi));
    bi.biSize        = sizeof(bi);
    bi.biWidth       = w;
    bi.biHeight      = h;
    bi.biPlanes      = 1;
    bi.biBitCount    = 8;
    bi.biCompression = BI_RGB;
    /* 256 entries, so the palette below is the one the DIB uses. */
    bi.biClrUsed     = 256;
    dc = GetDC(NULL);
    assert(dc != NULL);
    ps->dib = CreateDIBSection(dc, (BITMAPINFO *)&bi, DIB_RGB_COLORS,
                               &bits, NULL, 0);
    ReleaseDC(NULL, dc);
    assert(ps->dib != NULL);
    ps->bits   = (UBYTE *)bits;   /* owned by the DIB section */
    ps->width  = w;
    ps->height = h;
    ps->rowbuf = (UBYTE *)AllocMem((ULONG)w, MEMF_CLEAR);
    assert(ps->rowbuf != NULL);

    /* Pens 0 and 1 are black and white, as on the Amiga. The rest are
     * a greyscale ramp so a multi-plane source is at least readable
     * before step 8 does real colour. */
    ps->pal = (LOGPALETTE *)AllocMem(sizeof(LOGPALETTE) +
                                     (256 - 1) * sizeof(PALETTEENTRY),
                                     MEMF_CLEAR);
    assert(ps->pal != NULL);
    ps->pal->palVersion = 0x300;
    ps->pal->palNumEntries = 256;
    for (i = 0; i < 256; i++) {
        BYTE v = (BYTE)((i == 0) ? 0 : (i == 1) ? 255 : (i * 255) / 255);
        ps->pal->palPalEntry[i].peRed   = (BYTE)v;
        ps->pal->palPalEntry[i].peGreen = (BYTE)v;
        ps->pal->palPalEntry[i].peBlue  = (BYTE)v;
        ps->pal->palPalEntry[i].peFlags = 0;
    }
    ps->hpal = CreatePalette(ps->pal);
    assert(ps->hpal != NULL);
    TRACE("screen: dib=%p bits=%p rowbuf=%p hpal=%p\n",
          (void *)ps->dib, (void *)ps->bits, (void *)ps->rowbuf,
          (void *)ps->hpal);

    /* screen->BarLayer->rp is used by src/menu.c:445 and
     * src/dpinit2.c:79 to measure menu text. */
    rp  = (struct RastPort *)AllocMem(sizeof(*rp), MEMF_CLEAR);
    bar = (struct Layer *)AllocMem(sizeof(*bar), MEMF_CLEAR);
    assert(rp != NULL && bar != NULL);
    InitRastPort(rp);
    bar->rp = rp;
    s->BarLayer = bar;
    s->ViewPort.RPort = rp;
    s->ViewPort.Modes = ns->ViewModes;
    return s;
}

void CloseScreen(struct Screen *s) {
    struct PortableScreen *ps;
    if (s == NULL) return;
    ps = s->portable;
    if (ps != NULL) {
        if (ps->dib != NULL) DeleteObject(ps->dib);
        if (ps->hpal != NULL) DeleteObject(ps->hpal);
        if (ps->pal != NULL)
            FreeMem(ps->pal, sizeof(LOGPALETTE) + (256 - 1) * sizeof(PALETTEENTRY));
        if (ps->rowbuf != NULL) FreeMem(ps->rowbuf, (ULONG)ps->width);
        /* ps->bits belongs to the DIB section; not freed here. */
        FreeMem(ps, sizeof(*ps));
        }
    if (s->BarLayer != NULL) {
        if (s->BarLayer->rp != NULL)
            FreeMem(s->BarLayer->rp, sizeof(struct RastPort));
        FreeMem(s->BarLayer, sizeof(struct Layer));
        }
    FreeMem(s, sizeof(*s));
    assert(gScreens > 0);
    gScreens--;
}

/* ---- menus ---- */

/* src/menu.c numbers a menu item as (menunum << 5) + item. The Win32
 * command id carries the same information as (menunum << 8) | item. */
static HMENU BuildMenu(struct Menu *menu) {
    HMENU bar;
    WORD n;
    struct Menu *m;
    assert(menu != NULL);
    bar = CreateMenu();
    assert(bar != NULL);
    n = 0;
    for (m = menu; m != NULL; m = m->NextMenu, n++) {
        HMENU sub;
        struct MenuItem *it;
        WORD k;
        char label[128];
        const char *name;
        sub = CreateMenu();
        assert(sub != NULL);
        k = 0;
        for (it = m->FirstItem; it != NULL; it = it->NextItem, k++) {
            const char *text;
            if (it->SelectFill != NULL && it->SelectFill->IText != NULL)
                text = it->SelectFill->IText;
            else if (it->Command != NULL)
                text = (const char *)it->Command;
            else
                text = "";
            assert(strlen(text) < sizeof(label));
            strcpy(label, text);
            AppendMenuA(sub, MF_STRING, (UINT_PTR)(((n << 8) | k) & 0xffff), label);
        }
        name = (const char *)m->MenuName;
        if (name == NULL) name = "";
        assert(strlen(name) < sizeof(label));
        strcpy(label, name);
        AppendMenuA(bar, MF_POPUP, (UINT_PTR)sub, label);
    }
    return bar;
}

void SetMenuStrip(struct Window *w, struct Menu *menu) {
    struct PortableWindow *pw;
    assert(w != NULL && menu != NULL);
    pw = w->portable;
    assert(pw != NULL);
    if (pw->menu != NULL) {
        SetMenu(pw->hwnd, NULL);
        DestroyMenu(pw->menu);
        }
    pw->menu = BuildMenu(menu);
    SetMenu(pw->hwnd, pw->menu);
    DrawMenuBar(pw->hwnd);
}

void ClearMenuStrip(struct Window *w) {
    struct PortableWindow *pw;
    assert(w != NULL);
    pw = w->portable;
    assert(pw != NULL);
    if (pw->menu != NULL) {
        SetMenu(pw->hwnd, NULL);
        DestroyMenu(pw->menu);
        pw->menu = NULL;
        }
    DrawMenuBar(pw->hwnd);
}

static void SetMenuEnabled(struct Window *w, WORD menunum, BOOL on) {
    struct PortableWindow *pw;
    MENUITEMINFOA mii;
    int i;
    assert(w != NULL);
    pw = w->portable;
    assert(pw != NULL && pw->menu != NULL);
    i = menunum >> 5;
    memset(&mii, 0, sizeof(mii));
    mii.cbSize = sizeof(mii);
    mii.fMask  = MIIM_STATE;
    mii.fState = on ? MFS_ENABLED : MFS_DISABLED;
    if (i < 0 || i >= GetMenuItemCount(pw->menu)) return;
    SetMenuItemInfo(pw->menu, (UINT)i, TRUE, &mii);
    DrawMenuBar(pw->hwnd);
}

void OnMenu(struct Window *w, WORD menunum)  { SetMenuEnabled(w, menunum, TRUE); }
void OffMenu(struct Window *w, WORD menunum) { SetMenuEnabled(w, menunum, FALSE); }

/* ---- window ---- */

/* The NDK Window has `struct Layer *RPort`, but every src/ use of
 * w->RPort assigns it straight into a RastPort* (palette.c:1169,
 * palette.c:1249, dpinit.c:428). The value stored is therefore a
 * RastPort*, reached through the Layer slot. */
struct Window *OpenWindow(struct NewWindow *nw) {
    struct Window *w;
    struct PortableWindow *pw;
    struct RastPort *rp;
    struct BitMap *bm;
    DWORD style;
    const char *title;

    assert(nw != NULL);
    EnsureClass();
    w  = (struct Window *)AllocMem(sizeof(*w), MEMF_CLEAR);
    pw = (struct PortableWindow *)AllocMem(sizeof(*pw), MEMF_CLEAR);
    assert(w != NULL && pw != NULL);
    w->portable = pw;
    gWindows++;

    w->WScreen    = nw->Screen;
    w->LeftEdge   = nw->LeftEdge;
    w->TopEdge    = nw->TopEdge;
    w->Width      = nw->Width  > 0 ? nw->Width  : (WORD)640;
    w->Height     = nw->Height > 0 ? nw->Height : (WORD)400;
    w->Flags      = nw->Flags;
    w->IDCMPFlags = nw->IDCMPFlags;

    title = (const char *)nw->Title;
    if (title == NULL) title = "";
    style = (nw->Flags & BORDERLESS) ? (DWORD)WS_POPUP
                                     : (DWORD)WS_OVERLAPPEDWINDOW;
    pw->hwnd = CreateWindowExA(0, gClass, title, style,
                               CW_USEDEFAULT, CW_USEDEFAULT,
                               w->Width, w->Height,
                               NULL, NULL, gInst, NULL);
    assert(pw->hwnd != NULL);
    SetWindowLongPtr(pw->hwnd, GWLP_USERDATA, (LONG_PTR)w);

    rp = (struct RastPort *)AllocMem(sizeof(*rp), MEMF_CLEAR);
    assert(rp != NULL);
    InitRastPort(rp);
    bm = (struct BitMap *)AllocMem(sizeof(*bm), MEMF_CLEAR);
    assert(bm != NULL);
    TRACE("window: b bm=%p\n", (void *)bm);
    /* One pointer, not the 8 the Amiga struct declares. src/ indexes
     * Planes[i] up to Depth, so the array must be 8 wide even when
     * Depth is 1, or a 2-plane BitMap writes past the allocation. */
    bm->Planes = (PLANEPTR *)AllocMem(sizeof(PLANEPTR) * 8, MEMF_CLEAR);
    assert(bm->Planes != NULL);
    TRACE("window: c planes=%p\n", (void *)bm->Planes);
    bm->BytesPerRow = (UWORD)(((w->Width + 15) / 16) * 2);
    bm->Rows = w->Height;
    bm->Depth = 1;
    TRACE("window: d bpr=%u rows=%u\n", (unsigned)bm->BytesPerRow,
          (unsigned)bm->Rows);
    /* The plane is the window's own, BytesPerRow * Rows, NOT the
     * screen's 8bpp DIB. Pointing plane 0 at ps->bits made WritePixel
     * scatter bits through the DIB at 1bpp stride while PresentWindow
     * read the same memory back as a plane: two surfaces, one
     * allocation, and the window showed noise. */
    bm->Planes[0] = (PLANEPTR)AllocMem((ULONG)bm->BytesPerRow * bm->Rows,
                                       MEMF_CLEAR);
    assert(bm->Planes[0] != NULL);
    memset(bm->Planes[0], 0, (size_t)bm->BytesPerRow * bm->Rows);
    rp->BitMap = bm;
    /* RPort is a struct Layer * in the Amiga layout, but every src/ use
     * assigns it straight into a RastPort*, so the RastPort is stored in
     * the Layer slot. See the comment above. */
    w->RPort = (struct Layer *)rp;
    TRACE("window: e plane0=%p rport=%p\n", (void *)bm->Planes[0],
          (void *)w->RPort);

    /* No UpdateWindow here. Forcing a paint from inside OpenWindow runs
     * WndProc -> PresentWindow before the caller has drawn anything and
     * before OpenWindow has returned. The caller invalidates after it
     * draws; that is the only paint that should happen. */
    ShowWindow(pw->hwnd, SW_SHOW);
    TRACE("window: f shown=%d\n", IsWindowVisible(pw->hwnd) ? 1 : 0);
    return w;
}

void CloseWindow(struct Window *w) {
    struct PortableWindow *pw;
    struct RastPort *rp;
    struct BitMap *bm;
    if (w == NULL) return;
    rp = (struct RastPort *)w->RPort;
    if (rp != NULL) {
        bm = rp->BitMap;
        if (bm != NULL) {
            /* bm->Planes[0] is the screen DIB; only the BitMap dies. */
            if (bm->Planes != NULL) FreeMem(bm->Planes, sizeof(PLANEPTR));
            FreeMem(bm, sizeof(*bm));
            }
        FreeMem(rp, sizeof(*rp));
        }
    pw = w->portable;
    if (pw != NULL) {
        if (pw->menu != NULL) {
            SetMenu(pw->hwnd, NULL);
            DestroyMenu(pw->menu);
            }
        if (pw->hwnd != NULL) {
            HWND hwnd = pw->hwnd;
            /* WM_DESTROY clears w->portable, so the window proc can no
             * longer reach what is about to be freed. */
            pw->hwnd = NULL;
            w->portable = NULL;
            DestroyWindow(hwnd);
            }
        else
            w->portable = NULL;
        FreeMem(pw, sizeof(*pw));
        }
    FreeMem(w, sizeof(*w));
    assert(gWindows > 0);
    gWindows--;
}

void MoveWindow(struct Window *w, WORD x, WORD y) {
    struct PortableWindow *pw;
    RECT rc;
    assert(w != NULL);
    pw = w->portable;
    assert(pw != NULL);
    GetWindowRect(pw->hwnd, &rc);
    rc.left += x;  rc.right += x;
    rc.top  += y;  rc.bottom += y;
    SetWindowPos(pw->hwnd, NULL, rc.left, rc.top, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER);
    w->LeftEdge = (WORD)rc.left;
    w->TopEdge  = (WORD)rc.top;
}

void SizeWindow(struct Window *w, WORD dx, WORD dy) {
    struct PortableWindow *pw;
    RECT rc;
    assert(w != NULL);
    pw = w->portable;
    assert(pw != NULL);
    GetWindowRect(pw->hwnd, &rc);
    SetWindowPos(pw->hwnd, NULL, 0, 0,
                 (rc.right - rc.left) + dx, (rc.bottom - rc.top) + dy,
                 SWP_NOMOVE | SWP_NOZORDER);
    w->Width  = (WORD)(w->Width + dx);
    w->Height = (WORD)(w->Height + dy);
}

/* ---- title and pointer: v1 no-ops ---- */

void ShowTitle(struct Screen *s, BOOL showIt) {
    /* src/mainmag.c:352 hides the DPaint title while a requester is up.
     * The v1 window keeps its title bar, so there is nothing to hide. */
    (void)s;
    (void)showIt;
}

void SetPointer(struct Window *w, UWORD *sprite, WORD height,
                WORD width, WORD xoffs, WORD yoffs) {
    /* v1: the Amiga sprite is not turned into a Win32 cursor. */
    (void)w; (void)sprite; (void)height; (void)width; (void)xoffs; (void)yoffs;
}

void ClearPointer(struct Window *w) {
    (void)w;
}

/* ---- portable only ---- */

void PortablePump(void) {
    MSG msg;
    while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) { gDone = TRUE; return; }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
        }
}

BOOL PortableDone(void) { return gDone; }
void PortableQuit(void) { gDone = TRUE; }

WORD PortableMenuPick(void) {
    WORD v = gMenuPick;
    gMenuPick = 0xffff;
    return v;
}

void PortableInit(HINSTANCE inst) {
    gInst = inst;
    EnsureClass();
}

HWND PortableHwnd(struct Window *w) {
    struct PortableWindow *pw;
    assert(w != NULL);
    pw = w->portable;
    assert(pw != NULL);
    return pw->hwnd;
}