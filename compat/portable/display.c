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
#include "portable/input.h"
#include "portable/exec.h"
#include <amiga-stubs.h>   /* struct PropInfo, for slider pot updates
                              (cuts.c precedent; host-only header) */

/* Palette store (this file): 32 entries of 12-bit Amiga colour
 * (0x0RGB) that PresentWindow expands planes through. cuts.c
 * SetRGB4/GetRGB4/LoadRGB4 write here; one ViewPort on this host. */
static WORD gPalette[32];
static int gPaletteN = 0;

WORD PortablePaletteEntry(int index) {
    if (index < 0 || index >= 32) return 0;
    return gPalette[index];
}

int PortablePaletteCount(void) {
    return gPaletteN;
}

void PortablePaletteSet(int index, WORD color) {
    if (index < 0 || index >= 32) return;
    gPalette[index] = color;
    if (index + 1 > gPaletteN) gPaletteN = index + 1;
}

void PortablePaletteLoad(const WORD *colors, int count) {
    int i;
    if (colors == NULL || count <= 0) return;
    if (count > 32) count = 32;
    for (i = 0; i < count; i++) gPalette[i] = colors[i];
    gPaletteN = count;
}

struct PortableScreen {
    HBITMAP dib;     /* 24bpp, 640x400, bottom-up; B,G,R per pixel */
    UBYTE  *bits;    /* the DIB section, allocated by GDI */
    ULONG   stride;  /* bytes per DIB scanline, w * 3 padded to LONG */
    WORD    width;
    WORD    height;
    WORD    depth;   /* bitplanes of windows on this screen (ns->Depth) */
};

struct PortableWindow {
    HWND hwnd;
    HMENU menu;
    int menuH;   /* always 0 since presentation fix: see OpenWindow */
    struct Window *next;   /* gOpenWindows list */
    ULONG planeHash;       /* FNV over plane 0 at last present */
    BOOL  hashValid;
    int zoom;              /* integer presentation factor, 1..8;
                              1 = no zoom. Display-only: the Amiga
                              plane stays native size */
    HBITMAP dib;           /* zoom-scaled DIB, NULL when zoom == 1
                              (the screen DIB is presented as is) */
    UBYTE *dibBits;
    ULONG dibStride;
    WORD dibW, dibH;       /* scaled size in pixels */
    struct Gadget *firstGadget;  /* Intuition gadgets, AddGadget order */
    struct Gadget *downGadget;   /* gadget pressed on current down */
};

static HINSTANCE gInst;
static const char *gClass = "DeluxePaintPortable";
static BOOL  gDone = FALSE;
static WORD  gMenuPick = 0xffff;
static int   gScreens = 0;
static int   gWindows = 0;
/* Open windows, for PortablePresentAll (input.c GetMsg presents after
 * every pump so a frame drawn by src/ in the previous PListen
 * iteration reaches the screen before the next event is handled).
 * Singly linked through PortableWindow.next. */
static struct Window *gOpenWindows = NULL;

/* ---- zoom factor (DP_ZOOM_FACTOR) ----
 *
 * POC: env-var only, read once here at PortableInit. Unset or "1"
 * means no zoom; 2..8 enlarges the MAIN window (canvas, panel and
 * title strip are one bitmap, so the whole client scales) by exact
 * integer nearest-neighbor blocks. Anything else fails fast before
 * any window exists: one stderr line plus a MessageBox, because the
 * build is GUI-subsystem (-mwindows) and a double-click launch has
 * no console to show stderr on. Deferred, filed as follow-ups:
 * CLI flag, runtime toggle, auto-fit (hash:f23bc07b), palette
 * dialog scaling (hash:4451d7d6), DPI-awareness manifest
 * (hash:7a00749a), resizable window. Until the manifest lands the
 * app is DPI-unaware: Windows stretches the finished window at
 * 125%/150% scaling, making blocks uneven but never incorrect. */
#define ZOOM_MAX 8
static int gZoom = 1;          /* parsed factor, 1..ZOOM_MAX */
static int gZoomParsed = 0;    /* parse once, at PortableInit */

static void ZoomFail(const char *got, const char *why) {
    char msg[512];
    fprintf(stderr, "dpaint: DP_ZOOM_FACTOR=%s: %s\n", got, why);
    fflush(stderr);
    _snprintf(msg, sizeof msg,
              "DP_ZOOM_FACTOR=%s is not usable.\n\n%s\n\n"
              "Leave it unset, or set it to a whole number from 1 to %d.",
              got, why, ZOOM_MAX);
    msg[sizeof msg - 1] = 0;
    MessageBoxA(NULL, msg, "DeluxePaint", MB_OK | MB_ICONERROR);
}

static void ParseZoom(void) {
    const char *s;
    long v;
    char *end;
    int i;
    if (gZoomParsed) return;
    gZoomParsed = 1;
    s = getenv("DP_ZOOM_FACTOR");
    if (s == NULL || strcmp(s, "1") == 0) { gZoom = 1; return; }
    /* Plain decimal integer only: digits, whole string, value 2..8
     * ("1" handled above). Empty, padded, signed, decimal or junk
     * suffixes are all invalid by the same fail-fast rule. */
    if (*s == 0) { ZoomFail(s, "empty value"); abort(); }
    for (i = 0; s[i] != 0; i++)
        if (s[i] < '0' || s[i] > '9') { ZoomFail(s, "not a plain decimal integer"); abort(); }
    v = strtol(s, &end, 10);
    assert(end != NULL && *end == 0 && "zoom parse: trailing junk");
    if (v < 2 || v > ZOOM_MAX) {
        static char why[96];
        _snprintf(why, sizeof why, "value %ld is outside the supported range", v);
        why[sizeof why - 1] = 0;
        ZoomFail(s, why);
        abort();
    }
    gZoom = (int)v;
}

/* Worst-case outer size: client native*zoom by native*zoom, plus the
 * Win32 menu band. AdjustWindowRect on the scaled client is the exact
 * outer rect OpenWindow creates, so the fit test matches creation. */
static BOOL ZoomFitsWorkArea(int clientW, int clientH, RECT *work) {
    RECT wr;
    if (SystemParametersInfo(SPI_GETWORKAREA, 0, work, 0) == 0) {
        fprintf(stderr, "dpaint: SPI_GETWORKAREA failed: %lu\n",
                (unsigned long)GetLastError());
        abort();
    }
    wr.left = 0; wr.top = 0; wr.right = clientW; wr.bottom = clientH;
    AdjustWindowRect(&wr, (DWORD)(WS_POPUP | WS_SYSMENU), TRUE);
    return (wr.right - wr.left) <= (work->right - work->left) &&
           (wr.bottom - wr.top) <= (work->bottom - work->top);
}

static void ZoomRefuseOversize(int clientW, int clientH, const RECT *work) {
    char msg[512];
    fprintf(stderr,
            "dpaint: zoomed window %dx%d does not fit the %ldx%ld work area; refusing to start\n",
            clientW, clientH,
            (long)(work->right - work->left), (long)(work->bottom - work->top));
    fflush(stderr);
    _snprintf(msg, sizeof msg,
              "Zoomed window %dx%d does not fit the available "
              "%ldx%ld area.\n\nLower DP_ZOOM_FACTOR and try again.",
              clientW, clientH,
              (long)(work->right - work->left),
              (long)(work->bottom - work->top));
    msg[sizeof msg - 1] = 0;
    MessageBoxA(NULL, msg, "DeluxePaint", MB_OK | MB_ICONERROR);
    abort();
}

/* Trace to stderr, off unless the harness or a build flag asks for it.
 * A modal dialog would be indistinguishable from the hang it is meant
 * to diagnose, so this never blocks. */
#ifdef DISPLAY_TEST_TRACE
#define TRACE(...) do { fprintf(stderr, __VA_ARGS__); fflush(stderr); } while (0)
#else
#define TRACE(...) do { } while (0)
#endif

/* ---- window class ---- */

/* VK -> Amiga raw code, derived from src/keyjunk.c tables.
 * Returns 0xffff for unmapped (F11/F12, media, etc.): caller posts
 * nothing. Left/right modifiers distinguished via
 * GetAsyncKeyState so Lshift/Rshift and LAlt/RAlt land on the
 * right Amiga codes (0x60/0x61, 0x64/0x65); Amiga RightAlt and
 * Left/Right Command have no PC equivalent (0x65/0x66/0x67 are
 * never produced; AltGr arrives as VK_MENU with R pressed). */
static UWORD PortableVkToRaw(UWORD vk) {
    /* Letters/digits/symbols by Amiga raw index (unshChars order). */
    static const unsigned char letterRaw[26] = {
        0x20,0x35,0x33,0x22,0x14,0x25,0x24,0x26,0x17,0x27,0x28,0x29,0x37,
        0x36,0x18,0x19,0x10,0x13,0x21,0x12,0x16,0x32,0x11,0x34,0x15,0x31
    };
    if (vk >= 'A' && vk <= 'Z') return letterRaw[vk - 'A'];
    if (vk >= '0' && vk <= '9') {
        static const unsigned char digitRaw[10] = {
            0x0a,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09
        };
        return digitRaw[vk - '0'];
    }
    if (vk >= VK_F1 && vk <= VK_F10) return (UWORD)(0x50 + (vk - VK_F1));
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) {
        static const unsigned char padRaw[10] = {
            0x3c,0x1d,0x1e,0x1f,0x2d,0x2e,0x2f,0x3d,0x3e,0x3f
        };
        return padRaw[vk - VK_NUMPAD0];
    }
    switch (vk) {
    case VK_ESCAPE:   return 0x45;
    case VK_SPACE:    return 0x40;
    case VK_RETURN:   return 0x44;
    case VK_BACK:     return 0x41;
    case VK_TAB:      return 0x42;
    case VK_DELETE:   return 0x46;
    case VK_OEM_1:    return 0x29; /* ; */
    case VK_OEM_2:    return 0x3a; /* / */
    case VK_OEM_3:    return 0x00; /* ` */
    case VK_OEM_4:    return 0x1a; /* [ */
    case VK_OEM_5:    return 0x0d; /* backslash */
    case VK_OEM_6:    return 0x1b; /* ] */
    case VK_OEM_7:    return 0x2a; /* ' */
    case VK_OEM_MINUS: return 0x0b;
    case VK_OEM_PLUS:  return 0x0c;
    case VK_OEM_COMMA: return 0x38;
    case VK_OEM_PERIOD: return 0x39;
    case VK_MULTIPLY: return 0x5c; /* keypad * : no Amiga equiv, nearest */
    case VK_ADD:      return 0x5e;
    case VK_SUBTRACT: return 0x4a;
    case VK_DIVIDE:   return 0x5d;
    case VK_DECIMAL:  return 0x3c;
    case VK_UP:       return 0x4c;
    case VK_DOWN:     return 0x4d;
    case VK_RIGHT:    return 0x4e;
    case VK_LEFT:     return 0x4f;
    case VK_SHIFT:
        return (GetAsyncKeyState(VK_RSHIFT) & 0x8000) ? 0x61 : 0x60;
    case VK_LSHIFT:   return 0x60;
    case VK_RSHIFT:   return 0x61;
    case VK_CONTROL:  return 0x63;
    case VK_MENU:
        /* Was `? 0x64 : 0x64`: RightAlt (0x65) never emitted, so a
         * right-Alt keyup orphaned LeftAlt. On keydown the right
         * key is still down (0x8000 set); on keyup it is already
         * clear, so both sides can read left -- harmless, since
         * keyjunk ORs them into AltKey and WM_KILLFOCUS below
         * releases both sides anyway. */
        return (GetAsyncKeyState(VK_RMENU) & 0x8000) ? 0x65 : 0x64;
    case VK_LMENU:    return 0x64;
    case VK_RMENU:    return 0x64;
    case VK_CAPITAL:  return 0x62;
    case VK_HELP:     return 0x5f;
    case VK_HOME:     return 0xffff; /* no Amiga equivalent */
    case VK_END:      return 0xffff;
    case VK_PRIOR:    return 0xffff;
    case VK_NEXT:     return 0xffff;
    case VK_INSERT:   return 0xffff;
    default:          return 0xffff;
    }
}

/* FNV-1a over every plane plus the palette, because PresentWindow
 * now shows all planes through the palette: a planes-1..4-only
 * change or a palette-only change must still present. Kept in one
 * place so PresentWindow and PortablePresentAll agree. */
static ULONG PlaneHash(struct BitMap *bm) {
    ULONG h = 2166136261u, n = (ULONG)bm->BytesPerRow * bm->Rows, i;
    int p, depth = bm->Depth;
    if (depth < 1) depth = 1;
    if (depth > 8) depth = 8;
    for (p = 0; p < depth; p++) {
        if (bm->Planes[p] == NULL) continue;
        for (i = 0; i < n; i++) {
            h ^= bm->Planes[p][i];
            h *= 16777619u;
        }
    }
    {
        int c, cnt = PortablePaletteCount();
        for (c = 0; c < cnt; c++) {
            h ^= (ULONG)(WORD)PortablePaletteEntry(c);
            h *= 16777619u;
        }
    }
    return h;
}

static void PresentWindow(struct Window *w) {
    struct PortableWindow *pw;
    struct PortableScreen *ps;
    struct RastPort *rp;
    struct BitMap *bm;
    HDC dc, mem;
    HBITMAP old;
    RECT rc;
    WORD x, y;
    assert(w != NULL);
    pw = w->portable;
    assert(pw != NULL);
    if (w->WScreen == NULL) return;
    ps = w->WScreen->portable;
    assert(ps != NULL);
    if (ps->dib == NULL) return;

    /* Expand every plane of the window's RastPort through the
     * palette into the DIB, one scanline at a time, WITH a vertical
     * flip: plane row 0 is the TOP row, but this DIB is bottom-up
     * (positive biHeight), so memory row 0 displays at the BOTTOM.
     * Plane row y must land in DIB row (height-1-y). The old
     * 'no flip' note was wrong (measured: UNDO text-icon cell
     * matches its template 121/121 FLIPPED in screenshots,
     * 121/121 upright in the plane; symmetric test patterns hid it). */
    /* RPort holds a RastPort* in a Layer slot; see the comment above
     * OpenWindow. Going through ->rp would read the RastPort's first
     * field (BitMap) as if it were a Layer. */
    rp = (struct RastPort *)w->RPort;
    assert(rp != NULL);
    bm = rp->BitMap;
    assert(bm != NULL && bm->Planes[0] != NULL);
    /* 24bpp DIB, literal B,G,R per pixel (no GDI palette: measured
     * CreatePalette/RealizePalette dead on this host). Pixel colour
     * index = bits gathered across planes 0..Depth-1, looked up in
     * the cuts.c palette store; unset entries are black. The old
     * plane-0-only black/white expansion is gone: it hid every
     * loaded picture and every plane 1-4 drawing change. */
    {
        int depth = bm->Depth;
        WORD pal[32];
        int p, c;
        /* Zoom target: a per-window scaled DIB when this window is
         * zoomed, else the shared screen DIB at native size. The
         * expansion below replicates each source pixel into a z-by-z
         * block (integer nearest-neighbor, no blending). */
        UBYTE *dbits;
        ULONG dstride;
        int z;
        if (pw->dib != NULL) {
            dbits = pw->dibBits; dstride = pw->dibStride; z = pw->zoom;
        } else {
            dbits = ps->bits; dstride = ps->stride; z = 1;
        }
        assert(z >= 1 && z <= ZOOM_MAX);
        assert(ps->width > 0 && ps->height > 0);
        if (depth < 1) depth = 1;
        if (depth > 5) depth = 5;
        for (c = 0; c < 32; c++) pal[c] = PortablePaletteEntry(c);
        for (y = 0; y < ps->height; y++) {
            const UBYTE *rowbase[5];
            UBYTE *dst, *blocktop;
            int dy, k;
            ULONG rowbytes = (ULONG)ps->width * (ULONG)z * 3UL;
            for (p = 0; p < depth; p++)
                rowbase[p] = bm->Planes[p] ? bm->Planes[p] + (ULONG)y * bm->BytesPerRow : NULL;
            /* Bottom-up DIB: display row 0 (top) is the LAST memory
             * row. Source row y (0 = top) owns display rows
             * [y*z, y*z+z), i.e. memory rows [Hz-y*z-z, Hz-y*z-1].
             * blocktop is its first memory row; the block's other
             * rows lie at LOWER memory addresses (blocktop-dy*stride),
             * because y=0's block ends at the DIB end. */
            blocktop = dbits + (ULONG)((int)ps->height * z - 1 - (int)y * z) * dstride;
            dst = blocktop;
            for (x = 0; x < ps->width; x++) {
                int idx = 0;
                UBYTE bit = (UBYTE)(0x80u >> (x & 7));
                WORD col;
                UBYTE b0, b1, b2;
                for (p = 0; p < depth; p++)
                    if (rowbase[p] && (rowbase[p][x >> 3] & bit)) idx |= (1 << p);
                col = pal[idx & 31];
                b0 = (UBYTE)(((col & 15) * 255) / 15);
                b1 = (UBYTE)((((col >> 4) & 15) * 255) / 15);
                b2 = (UBYTE)((((col >> 8) & 15) * 255) / 15);
                for (k = 0; k < z; k++) {
                    dst[0] = b0; dst[1] = b1; dst[2] = b2;
                    dst += 3;
                }
            }
            for (dy = 1; dy < z; dy++)
                memcpy(blocktop - (ULONG)dy * dstride, blocktop, rowbytes);
        }
    }

    dc = GetDC(pw->hwnd);
    assert(dc != NULL);
    mem = CreateCompatibleDC(dc);
    assert(mem != NULL);
    old = (HBITMAP)SelectObject(mem, pw->dib != NULL ? pw->dib : ps->dib);
    GetClientRect(pw->hwnd, &rc);
    /* Present at client (0,0): client == plane size. The old code
     * grew the window by menuH but defined menuH as SM_CYMENU (20)
     * while the client stayed plane-sized, so plane row 0 landed at
     * client y=20, the bottom 20 plane rows clipped, and every click
     * was 20px above the picture (measured in screenshots). The Win32
     * menu band is reserved by the window manager above the client
     * area; a borderless WS_POPUP client starts below it. No offset
     * is needed anywhere: WndProc uses lp coords as-is. */
    BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteDC(mem);
    ReleaseDC(pw->hwnd, dc);
    /* Stamp what was just shown, whichever path got here (GetMsg
     * present-all or WM_PAINT expose), so the other path does not
     * redundantly re-present the identical frame. */
    pw->planeHash = PlaneHash(bm);
    pw->hashValid = TRUE;
}

/* Present every open window whose plane changed since its last
 * present. Called from GetMsg (input.c) after the Win32 pump: by
 * then the previous PListen iteration has finished drawing, so the
 * frame is current instead of one event stale. The old hook -
 * InvalidateRect in WndProc on each input event - dispatched
 * WM_PAINT inside the same pump that delivered the event, before
 * src/ had drawn its response, so every capture lagged one event
 * (measured: DOWN capture = pre-click icons, UP capture = inverted
 * icons; startup stayed black until first input). WM_PAINT still
 * presents (expose/resize safety net); the checksum - FNV over
 * plane 0, PresentWindow shows plane 0 only - keeps the ~166/s
 * idle GetMsg calls from re-expanding an unchanged frame. */
void PortablePresentAll(void) {
    struct Window *w;
    for (w = gOpenWindows; w != NULL; w = w->portable->next) {
        struct RastPort *rp = (struct RastPort *)w->RPort;
        struct BitMap *bm;
        struct PortableWindow *pw = w->portable;
        if (rp == NULL || pw == NULL || pw->hwnd == NULL) continue;
        bm = rp->BitMap;
        if (bm == NULL || bm->Planes[0] == NULL) continue;
        if (pw->hashValid && PlaneHash(bm) == pw->planeHash) continue;
        PresentWindow(w);   /* stamps the hash */
    }
}

/* Intuition gadget activation, synthesized (hash:edfc454c). On the
 * Amiga, Intuition hit-tests mouse events against the window's
 * gadget list and posts GADGETDOWN (press, for GADGIMMEDIATE
 * gadgets) and GADGETUP (release, for RELVERIFY/ENDGADGET) with
 * IAddress = the gadget. The portable layer never did this:
 * AddGadget was a no-op stub, so no gadget window (the Color
 * Palette dialog) could ever be clicked -- OK/Cancel/sliders dead,
 * dialog uncloseable (measured: paletteprobe OK-click and WM_CLOSE
 * both leave it alive). PortablePostEvent still gates by IDCMPFlags,
 * so windows that never subscribed (the main window) see nothing. */
/* Proportional-gadget potency from pointer position (hash:edfc454c).
 * Intuition maintains PropInfo VertPot/HorizPot from mouse motion
 * during a press; palette.c's getvalue() reads VertPot, so without
 * this synthesis sliders never change value (measured: drag probe
 * changed=0). Linear track mapping, clamped: top of a vertical
 * track = pot 0 (palette FromVertPotXXXX inverts it to full value).
 * Thumb-size (Body) accounting is skipped; the handler's own
 * conversions define the visible value range. */
static void PropPotUpdate(struct Gadget *g, int x, int y) {
    struct PropInfo *pi;
    int span, off;
    if (g == NULL || g->SpecialInfo == NULL) return;
    if (g->GadgetType != PROPGADGET) return;
    pi = (struct PropInfo *)g->SpecialInfo;
    if (pi->Flags & FREEVERT) {
        span = g->Height - 1;
        off = y - g->TopEdge;
        if (span <= 0) return;
        if (off < 0) off = 0;
        if (off > span) off = span;
        pi->VertPot = (UWORD)(((LONG)off * 0xffffL) / span);
    }
    if (pi->Flags & FREEHORIZ) {
        span = g->Width - 1;
        off = x - g->LeftEdge;
        if (span <= 0) return;
        if (off < 0) off = 0;
        if (off > span) off = span;
        pi->HorizPot = (UWORD)(((LONG)off * 0xffffL) / span);
    }
}

static struct Gadget *GadgetAt(struct Window *w, int x, int y) {
    struct PortableWindow *pw = w->portable;
    struct Gadget *g;
    if (pw == NULL) return NULL;
    for (g = pw->firstGadget; g != NULL; g = g->NextGadget) {
        if (x >= g->LeftEdge && x < g->LeftEdge + g->Width &&
            y >= g->TopEdge && y < g->TopEdge + g->Height)
            return g;
    }
    return NULL;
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
        /* The id is (menunum << 5) | itemindex; see BuildMenu.
         *
         * Recording it in gMenuPick is not enough: nothing ever read
         * gMenuPick (PortableMenuPick has no caller), so clicking a
         * menu item did nothing. src/ only learns about a menu pick
         * from an IntuiMessage with Class MENUPICK, whose Code it
         * decodes with MENUNUM/ITEMNUM/SUBNUM (pane.c:387). Post one. */
        gMenuPick = (WORD)LOWORD(wp);
        if (w != NULL) {
            /* Amiga posts MENUVERIFY before the menu opens; its
             * handler (pane.c) runs FixMenCols, which saves palette
             * regs 0/1/30/31. Without it, the MENUPICK handler's
             * UnFixMenCols restores never-saved svcol* (still zero)
             * and zeroes those regs on every menu pick (measured:
             * ILBM round-trip CMAP regs 1 and 30 saved as black).
             * Post MENUVERIFY first so save/restore pair up. */
            PortablePostEvent(w, MENUVERIFY, 0, 0, NULL,
                              w->MouseX, w->MouseY);
            PortablePostEvent(w, MENUPICK, (UWORD)LOWORD(wp), 0, NULL,
                              w->MouseX, w->MouseY);
        }
        return 0;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONUP: {
        /* Zoomed client coords divide back to native plane coords:
         * each native pixel owns a z-by-z block, so integer division
         * lands every click inside its own block. Zoom 1: identity,
         * and the client still starts at the plane origin (no
         * offset; see PresentWindow). */
        int x = (int)(short)LOWORD(lp);
        int y = (int)(short)HIWORD(lp);
        if (w != NULL && w->portable != NULL && w->portable->zoom > 1) {
            int z = w->portable->zoom;
            if (x >= 0) x /= z;
            if (y >= 0) y /= z;
        }
        UWORD but;
        /* The four messages are two independent bits: down/up, and
         * left/right. Both branches used to post SELECTDOWN, so a
         * release looked exactly like a press and src/ never saw but
         * return to 0: `case SELECTUP: if (but == 1)` (pane.c:383)
         * never ran, event stayed NONE, and CallMouseProc was never
         * called. The pointer looked dead and the picture never
         * changed. Measured on the host, not assumed. */
        switch (msg) {
        case WM_LBUTTONDOWN: but = SELECTDOWN; break;
        case WM_LBUTTONUP:   but = SELECTUP;   break;
        case WM_RBUTTONDOWN: but = MENUDOWN;   break;
        default:             but = MENUUP;     break;  /* WM_RBUTTONUP */
        }
        if (w != NULL) {
            PortableSetMouse(w, (WORD)x, (WORD)y);
            /* Gadget synthesis (hash:edfc454c): left press/release
             * over a registered gadget posts GADGETDOWN/GADGETUP
             * with IAddress=gadget, Intuition-style. UP goes to the
             * gadget that went down, even if released outside it.
             * MOUSEBUTTONS still posts below for every subscriber. */
            if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP) {
                struct PortableWindow *pw = w->portable;
                if (msg == WM_LBUTTONDOWN) {
                    struct Gadget *g = GadgetAt(w, x, y);
                    if (pw != NULL) pw->downGadget = g;
                    PropPotUpdate(g, x, y);
                    if (g != NULL && (g->Activation & GADGIMMEDIATE))
                        PortablePostEvent(w, GADGETDOWN, 0, 0, g,
                                          (WORD)x, (WORD)y);
                } else {
                    struct Gadget *g = pw ? pw->downGadget : NULL;
                    if (pw != NULL) pw->downGadget = NULL;
                    PropPotUpdate(g, x, y);
                    if (g != NULL &&
                        (g->Activation & (RELVERIFY | ENDGADGET)))
                        PortablePostEvent(w, GADGETUP, 0, 0, g,
                                          (WORD)x, (WORD)y);
                }
            }
            PortablePostEvent(w, MOUSEBUTTONS, but, 0, NULL,
                              (WORD)x, (WORD)y);
            /* No InvalidateRect here any more: it dispatched
             * WM_PAINT inside the pump that delivered this event,
             * before src/ drew its response - every frame was one
             * event stale (see PortablePresentAll). GetMsg presents
             * after the previous iteration's draws land. */
        }
        return 0;
    }
    case WM_MOUSEMOVE: {
        int x = (int)(short)LOWORD(lp);
        int y = (int)(short)HIWORD(lp);
        if (w != NULL && w->portable != NULL && w->portable->zoom > 1) {
            int z = w->portable->zoom;
            if (x >= 0) x /= z;
            if (y >= 0) y /= z;
        }
        if (w != NULL) {
            PortableSetMouse(w, (WORD)x, (WORD)y);
            /* Slider tracking during a hold (hash:edfc454c): the
             * palette handler spins in waiting_for_gadget_up()
             * re-reading VertPot, so live pot updates here drive
             * the value (thumb rendering stays Intuition's --
             * RefreshGadgets is still a stub, documented gap). */
            if (w->portable != NULL && w->portable->downGadget != NULL)
                PropPotUpdate(w->portable->downGadget, x, y);
            PortablePostEvent(w, MOUSEMOVE, 0, 0, NULL, (WORD)x, (WORD)y);
            /* No InvalidateRect: see WM_LBUTTONDOWN above. */
        }
        return 0;
    }
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
    case WM_KEYUP:
    case WM_SYSKEYUP: {
        /* Alt+key is Win32 menu/system territory, not a DPaint rawkey:
         * Alt+P opens Picture (labels carry & mnemonics, BuildMenu),
         * arrows/Enter navigate the open menu, Alt+Space/F4 are system
         * commands. Swallowing SYSKEYDOWN here (old code: return 0 for
         * everything) starved DefWindowProc of all of it, and the P
         * still posted RAWKEY 'p' -> ShowPallet() (user report
         * 2026-12-14: Alt+P, Up, Enter showed the palette dialog).
         * Defer Alt-modified keys to DefWindowProc entirely; src/
         * learns only the resulting WM_COMMAND/MENUPICK (and the
         * F4/Space syscommands, handled below/above as before).
         * Alt keydown itself (VK_MENU) must defer too, or the menu
         * never arms. Plain keys keep the RAWKEY path. */
        if ((wp == VK_MENU || wp == VK_LMENU || wp == VK_RMENU ||
             (GetAsyncKeyState(VK_MENU) & 0x8000)) &&
            wp != VK_F4) {
            /* VK_F4 falls through: handled just below. */
            return DefWindowProc(hwnd, msg, wp, lp);
        }
        /* Alt+F4 must be handled here, not left to DefWindowProc.
         * DefWindowProc turns Alt+F4 into WM_CLOSE, but returning 0
         * from WM_SYSKEYDOWN swallows it first, so the default never
         * runs and the window does not close. Measured: with this
         * return 0 and no F4 case, Alt+F4 did nothing.
         *
         * VK_F4 with the Alt bit set is the user's quit gesture, so it
         * posts the same thing the close box does. Down only: the
         * keyup must not re-post quit. */
        if (wp == VK_F4 && (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN)) {
            if (w != NULL) {
                PortablePostEvent(w, CLOSEWINDOW, 0, 0, NULL,
                                  w->MouseX, w->MouseY);
                PortablePostEvent(w, MENUPICK, QUIT_MENU_ITEM, 0, NULL,
                                  w->MouseX, w->MouseY);
            }
            return 0;
        }
        /* Translate VK to Amiga raw code for CharFromKeyCode
         * (src/keyjunk.c:75), which indexes unshChars[]/shftChars[]
         * by raw order and sets Lshift/Rshift/Ctrl/Caps from codes
         * 0x60..0x67. Posting the raw VK made every key wrong:
         * VK_F9=0x78 died at `(code&0x70)==0x70 -> NoChar` before
         * the F-key range check, VK_A=0x41 read unshChars[65]=0x08.
         * MapVirtualKey-to-scancode was measured wrong earlier
         * (PC set-1 != Amiga raw: A scancode 0x1e reads as '2').
         * The table in PortableVkToRaw is derived from keyjunk's
         * own tables: raw = index of the unshifted char,
         * F1..F10 = 0x50..0x59, arrows 0x4C..0x4F, ESC 0x45,
         * space 0x40, enter 0x44, backspace 0x41, tab 0x42,
         * delete 0x46. Numpad digits map to keypad raws (src uses
         * 1..7 for IncRGB). Keyup sets bit 0x80 (downStroke clear
         * in keyjunk); the old code posted no keyups at all, so
         * modifiers never released. Unmapped keys post nothing. */
        {
            UWORD raw = PortableVkToRaw((UWORD)wp);
            if (raw != 0xffff && w != NULL) {
                if (msg == WM_KEYUP || msg == WM_SYSKEYUP)
                    raw = (UWORD)(raw | 0x80);
                PortablePostEvent(w, RAWKEY, raw, 0,
                                  (void *)(ULONG_PTR)lp, w->MouseX, w->MouseY);
            }
        }
        return 0;
    }
    case WM_KILLFOCUS:
        /* A keyup lost to focus change (Alt+Tab while Shift held)
         * orphans that side in keyjunk's Lshift/Rshift flags
         * forever: ShiftKey stays set, Constrain() never clears
         * CONS_HORIZ/VERT, one axis locks. Symmetric release of
         * both sides is safe: keyjunk ORs each pair, and a key
         * still physically held re-asserts on its next keydown
         * (auto-repeat); on refocus the user re-presses. */
        if (w != NULL) {
            static const UWORD mods[] = { 0x60, 0x61, 0x63, 0x64, 0x65 };
            unsigned i;
            for (i = 0; i < sizeof(mods) / sizeof(mods[0]); i++)
                PortablePostEvent(w, RAWKEY, (UWORD)(mods[i] | 0x80), 0,
                                  NULL, w->MouseX, w->MouseY);
        }
        return 0;
    case WM_SYSCOMMAND:
        /* The system menu (Alt+Space, or the title bar's menu) sends
         * SC_CLOSE for Close. The borderless window has no title bar to
         * click, but Alt+Space still opens the menu, so this is a
         * second user-reachable quit. */
        if ((wp & 0xfff0) == SC_CLOSE) {
            if (w != NULL) {
                PortablePostEvent(w, CLOSEWINDOW, 0, 0, NULL,
                                  w->MouseX, w->MouseY);
                PortablePostEvent(w, MENUPICK, QUIT_MENU_ITEM, 0, NULL,
                                  w->MouseX, w->MouseY);
            }
            return 0;
        }
        return DefWindowProc(hwnd, msg, wp, lp);
    case WM_CLOSE:
        /* The close box, Alt+F4 and the system menu all arrive here.
         *
         * Posting CLOSEWINDOW is not enough, and this is the whole
         * reason the program could not be quit: src/ treats
         * CLOSEWINDOW as "abort the quit", not "quit" --
         * `case CLOSEWINDOW: stopFlag = FALSE; break;` (pane.c:413).
         * PListen's loop breaks only when stopFlag is set
         * (pane.c:279), and the only thing that sets it is PaneStop()
         * (pane.c:101), reached from the Project menu's Quit item.
         *
         * So the close box posts the same MENUPICK that item does:
         * menu 0 (Picture), item 7, which is (0 << 5) | 7. src/ then
         * runs its own DoPic -> PaneStop path and quits from inside
         * PListen, which is the only way out the drop provides.
         *
         * CLOSEWINDOW is still posted first, because src/ uses it to
         * take the window down (dpinit.c:338 CloseDisplay); the
         * MENUPICK is what actually ends the loop. */
        if (w != NULL) {
            PortablePostEvent(w, CLOSEWINDOW, 0, 0, NULL,
                              w->MouseX, w->MouseY);
            PortablePostEvent(w, MENUPICK, QUIT_MENU_ITEM, 0, NULL,
                              w->MouseX, w->MouseY);
        }
        return 0;
    case WM_NCHITTEST: {
        /* Window move, attempt 3 (hash:c884c593). src/ asks for
         * BORDERLESS (dpinit.c): no caption, so Windows gives no drag
         * handle. Measured geometry (build/menubarprobe.c): Win32 menu
         * band is 20px above the client (screen y 0..19), menu items
         * occupy x 0..218, blank white remainder x>218 -- exactly the
         * grab spot the user picked ("ONLY the white menu bar where
         * there is no text -- NOT anywhere you draw or have tool
         * panel"). A click there hit-tests HTMENU today and does
         * nothing draggable.
         *
         * Attempt 2 (client top strip y<11 -> HTCAPTION) dragged in
         * probes but was impossible for the user to grab. Replaced:
         * WM_NCLBUTTONDOWN below converts a press in the blank band
         * into a caption drag. NCHITTEST itself stays default
         * (HTMENU in band, HTCLIENT in client) so dropdowns, mnemonics
         * and paint clicks are untouched. */
        POINT pt;
        pt.x = (int)(short)LOWORD(lp);
        pt.y = (int)(short)HIWORD(lp);
        if (w != NULL && w->portable != NULL && w->portable->menu != NULL) {
            /* Menu band = client rows <0 down to -SM_CYMENU. Blank =
             * x right of the last top-level item (measured via
             * GetMenuItemRect per call: menus rebuild rarely, and a
             * hit-test is cheap next to a present). GetMenuItemRect
             * returns SCREEN coords: convert its right edge to
             * client, or the comparison breaks as soon as the
             * window moves (measured: band drag worked once at
             * left=0, dead after moving to left=70). */
            POINT spt;
            spt.x = (int)(short)LOWORD(lp);
            spt.y = (int)(short)HIWORD(lp);
            if (ScreenToClient(hwnd, &pt) &&
                pt.y < 0 && pt.y >= -GetSystemMetrics(SM_CYMENU)) {
                HMENU bar = w->portable->menu;
                int n = GetMenuItemCount(bar);
                if (n > 0) {
                    RECT ir;
                    if (GetMenuItemRect(hwnd, bar, (UINT)(n - 1), &ir)) {
                        POINT edge;
                        edge.x = ir.right; edge.y = ir.top;
                        ScreenToClient(hwnd, &edge);
                        if (pt.x + 2 > edge.x) {
                            /* +2 slop: last item's right edge is the
                             * text end; keep a hair of grace so the
                             * drag zone starts immediately after it. */
                            return HTCAPTION;
                        }
                    }
                }
            }
        }
        return DefWindowProc(hwnd, msg, wp, lp);
        }
    case WM_NCLBUTTONDOWN: {
        /* The blank-menu-band press: NCHITTEST said HTCAPTION, so
         * Windows is already starting its caption drag. Nothing to
         * add -- fall through to DefWindowProc. (Kept explicit so
         * the drag path is greppable and the old client-strip
         * behavior is not silently resurrected.) */
        return DefWindowProc(hwnd, msg, wp, lp);
        }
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
    /* A NULL instance cannot own a window class: RegisterClass fails
     * with ERROR_PROC_NOT_FOUND (126) and the assert below fires with
     * no clue why. Say so here. */
    assert(gInst != NULL && "PortableInit(NULL): no HINSTANCE");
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
    if (RegisterClass(&wc) == 0) {
        fprintf(stderr, "RegisterClass(%s) failed: %lu\n", gClass,
                (unsigned long)GetLastError());
        abort();
    }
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

    /* 24bpp, BOTTOM-UP (positive biHeight), B,G,R per pixel, no
     * palette. Palette-based paths do not work on this host:
     * CreatePalette succeeds, RealizePalette returns 0 and the window
     * renders with the default palette, which is why the background was
     * green and the X blue. Literal RGB is immune to all of that. The
     * Amiga plane stays 1bpp planar in memory; only this expansion is
     * 24bpp. Bottom-up so plane row 0, the Amiga bottom row, is also
     * row 0 here and no flip is needed anywhere. */
    memset(&bi, 0, sizeof(bi));
    bi.biSize        = sizeof(bi);
    bi.biWidth       = w;
    bi.biHeight      = h;
    bi.biPlanes      = 1;
    bi.biBitCount    = 24;
    bi.biCompression = BI_RGB;
    dc = GetDC(NULL);
    assert(dc != NULL);
    ps->dib = CreateDIBSection(dc, (BITMAPINFO *)&bi, DIB_RGB_COLORS,
                               &bits, NULL, 0);
    ReleaseDC(NULL, dc);
    assert(ps->dib != NULL);
    ps->bits   = (UBYTE *)bits;   /* owned by the DIB section */
    ps->width  = w;
    ps->height = h;
    ps->depth  = ns->Depth > 0 ? (WORD)ns->Depth : 1;
    /* A 24bpp scanline is w*3 bytes, already a multiple of 4 when w is
     * a multiple of 4, but the DIB stride is always LONG-aligned. */
    ps->stride = (ULONG)(((w * 3) + 3) & ~3UL);
    TRACE("screen: dib=%p bits=%p stride=%lu\n",
          (void *)ps->dib, (void *)ps->bits, (unsigned long)ps->stride);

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

/* src/menu.c numbers a menu item as (menunum << 5) + item, and
 * DoMenEvent decodes it with ITEMNUM/MENUNUM/SUBNUM, which are defined
 * in portable/display.h to match. The item is the low 5 bits, the menu
 * starts at bit 5, and the subitem is above that at bit 10.
 *
 * This used to pack (menunum << 8) | item, which does not agree with
 * src/: item 6 of menu 1 became 0x0106, and MENUNUM(0x0106) is 8 -- a
 * menu that does not exist. A Win32 command id must decode to the menu
 * and item src/ expects, so the two packings are one format, not two.
 *
 * The subitem field is left 0. BuildMenu has one level of submenu and
 * appends every item in it with its own index, so a Win32 command id
 * carries the item and never a subitem. The SubInit items (picMI[5],
 * picMI[6] and the rest) are the ones src/ reads a subitem from, and
 * they reach DoMenEvent through the menu path, not this one; filling in
 * bits 10+ belongs with the menu-behaviour work, not with the link. */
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
            /* ItemFill is the label. MIInit, SubInit and FirstSub
             * (src/menu.c:50-52) put the IntuiText* there and leave
             * SelectFill NULL; SelectFill is the selected-state text
             * that src/ swaps in while an item is highlighted
             * (src/menu.c:427, src/dpinit2.c:50). Reading SelectFill
             * first made every label empty, which is what the blank
             * menu items were. */
            if (it->ItemFill != NULL &&
                ((struct IntuiText *)it->ItemFill)->IText != NULL)
                text = ((struct IntuiText *)it->ItemFill)->IText;
            else if (it->SelectFill != NULL && it->SelectFill->IText != NULL)
                text = it->SelectFill->IText;
            else if (it->Command != NULL)
                text = (const char *)it->Command;
            else
                text = "";
            assert(strlen(text) < sizeof(label));
            strcpy(label, text);
            /* & mnemonic: first alphabetic char gets Alt+key access
             * (Alt+P Picture, Alt+B Brush...). Without it Win32 menus
             * are mouse-only. Item labels repeat initials (Save /
             * Save As both S): Win32 cycles on repeated Alt+key
             * presses, which is acceptable. Existing & in a label
             * would be taken literally by Windows as the mnemonic;
             * src labels contain none (menu.c it* texts). */
            {
                char *p = label;
                while (*p && !((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z'))) p++;
                if (*p) {
                    memmove(p + 1, p, strlen(p) + 1);
                    *p = '&';
                }
            }
            AppendMenuA(sub, MF_STRING,
                        (UINT_PTR)(((n << 5) | k) & 0xffff), label);
        }
        name = (const char *)m->MenuName;
        if (name == NULL) name = "";
        assert(strlen(name) < sizeof(label));
        strcpy(label, name);
        /* & mnemonic on top menus too (Alt+P/B/M/F...), same rule
         * as items above. Note the Win32 menu bar is drawn by
         * Windows above the client area; src's own strip text
         * inside the client is unaffected. */
        {
            char *p = label;
            while (*p && !((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z'))) p++;
            if (*p) {
                memmove(p + 1, p, strlen(p) + 1);
                *p = '&';
            }
        }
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

/* src/ passes a packed code, and the only caller (menu.c SetModeMenu)
 * packs it transposed versus a menu pick: ModeMINum(j) = (j<<5)|2,
 * item in the high bits, menu number in the low bits. Decoding with
 * >>5 gave the ITEM index, which was then used as a top-level menu
 * position - OffMenu for mode 0 greyed the whole Picture menu and
 * mode 2 greyed Mode (measured by menu-state probe: startup states
 * 0x3 on Picture and Mode only; Load Fonts rebuilt the menu via
 * SetMenuStrip and masked it). Decode item=code>>5, menu=code&31 and
 * toggle that item inside its popup, which is what OffMenu means. */
static void SetMenuEnabled(struct Window *w, WORD menunum, BOOL on) {
    struct PortableWindow *pw;
    MENUITEMINFOA mii;
    HMENU sub;
    int menu, item;
    assert(w != NULL);
    pw = w->portable;
    assert(pw != NULL && pw->menu != NULL);
    menu = menunum & 31;
    item = (menunum >> 5) & 31;
    if (menu < 0 || menu >= GetMenuItemCount(pw->menu)) return;
    sub = GetSubMenu(pw->menu, menu);
    assert(sub != NULL);
    if (item < 0 || item >= GetMenuItemCount(sub)) return;
    memset(&mii, 0, sizeof(mii));
    mii.cbSize = sizeof(mii);
    mii.fMask  = MIIM_STATE;
    mii.fState = on ? MFS_ENABLED : MFS_DISABLED;
    SetMenuItemInfo(sub, (UINT)item, TRUE, &mii);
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
    pw->next = gOpenWindows;
    gOpenWindows = w;

    w->WScreen    = nw->Screen;
    w->LeftEdge   = nw->LeftEdge;
    w->TopEdge    = nw->TopEdge;
    w->Width      = nw->Width  > 0 ? nw->Width  : (WORD)640;
    w->Height     = nw->Height > 0 ? nw->Height : (WORD)400;
    w->Flags      = nw->Flags;
    w->IDCMPFlags = nw->IDCMPFlags;

    title = (const char *)nw->Title;
    if (title == NULL) title = "";

    /* On the Amiga, Intuition creates the window's UserPort inside
     * OpenWindow; src/ never calls CreatePort for a window (only
     * print.c and timer.c make ports of their own). The portable layer
     * must do the same, or every w->UserPort dereference in src/ faults.
     * The name is what src/hook.c and FindPort would look up. */
    w->UserPort = CreatePort(title, 0);
    assert(w->UserPort != NULL);

    /* BORDERLESS is what src/ asks for (dpinit.c:418): the Amiga screen
     * has no title bar and DPaint's window is a plain rectangle.
     *
     * WS_POPUP alone gives no decoration at all, and that is not
     * survivable: there is no close box, Alt+F4 is not handled by src/,
     * and PListen only ends from PaneStop(). The window could not be
     * quit by any means a user has.
     *
     * So the borderless window keeps WS_SYSMENU, which is the close box
     * and the Alt+F4 path. WS_POPUP | WS_SYSMENU is the documented
     * combination for a borderless window that can still be closed.
     * Measured on this host: the style reads back WS_POPUP | WS_SYSMENU
     * with no WS_CAPTION, so there is no title bar, and WM_CLOSE
     * arrives from the close box and from Alt+F4. */
    style = (nw->Flags & BORDERLESS) ? (DWORD)(WS_POPUP | WS_SYSMENU)
                                     : (DWORD)WS_OVERLAPPEDWINDOW;
    /* Client area is exactly Width x Height (the Amiga plane size).
     * The old code grew the outer rect by SM_CYMENU here while
     * PresentWindow Bltd at y=menuH into a client that was already
     * plane-sized: 20px dead band on top, 20 rows clipped below,
     * clicks 20px high. menuH stays as a field (always 0) so the
     * struct shape does not churn; nothing subtracts it any more. */
    pw->menuH = 0;
    {
        /* CreateWindowEx size is the OUTER rect. Passing plane size
         * directly shrank the client by the menu band (320x180 for a
         * 320x200 plane, measured): bottom 20 rows unreachable.
         * AdjustWindowRect gives the outer size for a client of
         * exactly Width x Height, menu included.
         *
         * Zoom (DP_ZOOM_FACTOR, POC): only the window that IS the
         * screen (native size == screen size, i.e. the main window)
         * scales. The palette dialog and the 1x1 CloseWB dummy stay
         * 1x; scaling them is filed follow-up work. A zoomed window
         * that does not fit the primary work area refuses to start,
         * and one that fits opens at the work-area top-left so the
         * menu-band drag handle is always reachable. Fixed size:
         * no resize style, relaunch to change factor. */
        RECT wr;
        int zx = nw->Width, zy = nw->Height;
        /* Honor the Amiga LeftEdge/TopEdge (hash:edfc454c): the
         * palette dialog specifies PALETTE_X/Y and its moved-window
         * detection compares against them. CW_USEDEFAULT cascaded
         * it to (0,0) over the main window regardless. Zoomed main
         * below overrides with the work-area origin. */
        int cx = nw->LeftEdge, cy = nw->TopEdge;
        struct PortableScreen *sps = w->WScreen ? w->WScreen->portable : NULL;
        if (gZoom > 1 && sps != NULL &&
            nw->Width == (int)sps->width &&
            nw->Height == (int)sps->height) {
            RECT work;
            pw->zoom = gZoom;
            pw->dibW = (WORD)(sps->width * gZoom);
            pw->dibH = (WORD)(sps->height * gZoom);
            zx = pw->dibW; zy = pw->dibH;
            if (!ZoomFitsWorkArea(zx, zy, &work))
                ZoomRefuseOversize(zx, zy, &work);
            cx = work.left; cy = work.top;
            {
                /* Per-window scaled DIB, bottom-up like the screen
                 * one; PresentWindow replicates pixels into it. */
                BITMAPINFOHEADER bi;
                HDC dc;
                void *bits = NULL;
                memset(&bi, 0, sizeof bi);
                bi.biSize = sizeof bi;
                bi.biWidth = pw->dibW;
                bi.biHeight = pw->dibH;
                bi.biPlanes = 1;
                bi.biBitCount = 24;
                bi.biCompression = BI_RGB;
                dc = GetDC(NULL);
                assert(dc != NULL);
                pw->dib = CreateDIBSection(dc, (BITMAPINFO *)&bi,
                                           DIB_RGB_COLORS, &bits, NULL, 0);
                ReleaseDC(NULL, dc);
                assert(pw->dib != NULL);
                pw->dibBits = (UBYTE *)bits;
                pw->dibStride = (ULONG)(((pw->dibW * 3) + 3) & ~3UL);
            }
        } else {
            pw->zoom = 1;
        }
        wr.left = 0; wr.top = 0; wr.right = zx; wr.bottom = zy;
        /* Menu-band reservation only for the window that will carry
         * a Win32 menu (the main window, same size==screen predicate
         * as zoom). AdjustWindowRect(TRUE) grows the outer rect by
         * SM_CYMENU; with no menu ever set (palette dialog) the
         * client stays 20px taller than the Amiga plane: a garbage
         * band below the last plane row (measured: palette client
         * 137x165 for a 137x145 plane, hash:edfc454c). */
        {
            BOOL wantMenu = (sps != NULL &&
                             nw->Width == (int)sps->width &&
                             nw->Height == (int)sps->height) ? TRUE : FALSE;
            AdjustWindowRect(&wr, style, wantMenu);
        }
        pw->hwnd = CreateWindowExA(0, gClass, title, style,
                               cx, cy,
                               wr.right - wr.left, wr.bottom - wr.top,
                               NULL, NULL, gInst, NULL);
    }
    assert(pw->hwnd != NULL);
    SetWindowLongPtr(pw->hwnd, GWLP_USERDATA, (LONG_PTR)w);

    rp = (struct RastPort *)AllocMem(sizeof(*rp), MEMF_CLEAR);
    assert(rp != NULL);
    InitRastPort(rp);
    bm = (struct BitMap *)AllocMem(sizeof(*bm), MEMF_CLEAR);
    assert(bm != NULL);
    TRACE("window: b bm=%p\n", (void *)bm);
    /* Planes[8] is inline (NDK layout); AllocMem(MEMF_CLEAR) above
     * already zeroed it. Depth follows the screen (ns->Depth): a
     * 1-plane window bitmap silently dropped planes 1-4 on every
     * hidbm->screen refresh copy, so loaded pictures and multi-plane
     * drawing presented as colour index 0/1 only (hash:1e0dcbf1). */
    TRACE("window: c planes=%p\n", (void *)bm->Planes);
    bm->BytesPerRow = (UWORD)(((w->Width + 15) / 16) * 2);
    bm->Rows = w->Height;
    {
        struct PortableScreen *sps = w->WScreen ? w->WScreen->portable : NULL;
        int d = sps ? sps->depth : 1;
        int p;
        if (d < 1) d = 1;
        if (d > 8) d = 8;
        bm->Depth = (UBYTE)d;
        /* Each plane is the window's own, BytesPerRow * Rows (not
         * the screen DIB: pointing plane 0 there made WritePixel
         * scatter bits at 1bpp stride while PresentWindow read the
         * same memory back as a plane - noise). */
        for (p = 0; p < d; p++) {
            bm->Planes[p] = (PLANEPTR)AllocMem(
                (ULONG)bm->BytesPerRow * bm->Rows, MEMF_CLEAR);
            assert(bm->Planes[p] != NULL);
            memset(bm->Planes[p], 0, (size_t)bm->BytesPerRow * bm->Rows);
        }
    }
    TRACE("window: d bpr=%u rows=%u\n", (unsigned)bm->BytesPerRow,
          (unsigned)bm->Rows);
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
    struct Window **link;
    if (w == NULL) return;
    for (link = &gOpenWindows; *link != NULL; link = &(*link)->portable->next)
        if (*link == w) { *link = w->portable->next; break; }
    rp = (struct RastPort *)w->RPort;
    if (rp != NULL) {
        bm = rp->BitMap;
        if (bm != NULL) {
            /* Planes is inline; only the BitMap allocation dies. The
             * plane buffer itself was window-owned and leaks with the
             * window on the Amiga model too (src frees it separately
             * where it allocates); v1 process is exiting by now. */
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
        if (pw->dib != NULL) {
            DeleteObject(pw->dib);
            pw->dib = NULL;
            pw->dibBits = NULL;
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
    /* The port was made here, so it dies here. src/ replies to every
     * message it takes, so the queue is normally empty; DeletePort drops
     * whatever is left rather than leaking it past the pool. */
    if (w->UserPort != NULL) {
        DeletePort(w->UserPort);
        w->UserPort = NULL;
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

/* Plain-name CloseWindow/MoveWindow/SizeWindow wrappers live in
 * winclose.c: this TU includes windows.h, whose declarations of
 * CloseWindow/MoveWindow conflict with the Amiga prototypes
 * (measured). See that file's comment (hash:edfc454c). */

/* ---- portable only ---- */

void PortablePump(void) {
    MSG msg;
    while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) { gDone = TRUE; return; }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
        }
}

/* Pump until the queue is empty or ms elapses. Returns TRUE when the
 * loop should end (WM_QUIT). Wait calls this between bounded waits: one
 * thread owns the message queue, so the pump has to happen on the same
 * thread that blocks, and it cannot block indefinitely or WM_PAINT and
 * WM_CLOSE would never arrive. */
BOOL PortablePumpWait(DWORD ms) {
    MSG msg;
    BOOL quit = FALSE;
    DWORD until = GetTickCount() + ms;
    /* Timer device: exec.c arms requests with deadlines; nobody
     * called PortableTimerTick on the host path, so PListen's
     * Wait(timer|mouse) only ever woke on mouse. Fire due ticks
     * each pump slice (WAITTIME is 6000us in pane.c; sub-ms
     * granularity is not needed for v1). */
    PortableTimerTick();
    for (;;) {
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) { gDone = TRUE; return TRUE; }
            TranslateMessage(&msg);
            DispatchMessage(&msg);
            }
        if (GetTickCount() >= until) return quit;
        Sleep(1);
    }
}

BOOL PortableDone(void) { return gDone; }
void PortableQuit(void) { gDone = TRUE; }

WORD PortableMenuPick(void) {
    WORD v = gMenuPick;
    gMenuPick = 0xffff;
    return v;
}

void PortableInit(void *hInstance) {
    gInst = (HINSTANCE)hInstance;
    ParseZoom();   /* fail fast here: no window exists yet */
    EnsureClass();
}

/* Intuition gadget registration breadth-first append (hash:edfc454c).
 * Every src/ caller passes position -1 (palette.c only). Hit order
 * is registration order; palette gadgets never overlap. Called from
 * cuts.c AddGadget, which keeps the Amiga signature. */
void PortableAddGadget(void *window, void *gadget) {
    struct Window *w = (struct Window *)window;
    struct Gadget *g = (struct Gadget *)gadget;
    struct Gadget *tail;
    assert(w != NULL && w->portable != NULL);
    assert(g != NULL);
    g->NextGadget = NULL;
    if (w->portable->firstGadget == NULL) {
        w->portable->firstGadget = g;
        return;
    }
    for (tail = w->portable->firstGadget; tail->NextGadget != NULL;
         tail = tail->NextGadget)
        ;
    tail->NextGadget = g;
}

void *PortableHwnd(struct Window *w) {
    struct PortableWindow *pw;
    assert(w != NULL);
    pw = w->portable;
    assert(pw != NULL);
    return (void *)pw->hwnd;
}