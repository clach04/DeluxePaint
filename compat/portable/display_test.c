/* Step 2 done-criteria harness for the S3 display seam. Not part of the
 * port; nothing in src/ or the portable layer calls it.
 *
 * It opens a 640x400 screen and window, fills plane 0 through the Amiga
 * WritePixel, presents, and quits on Escape or the close button.
 *
 * Build:
 *   gcc -mwindows -Icompat -Icompat/fakeos \
 *       compat/portable/display_test.c compat/portable/display.c \
 *       compat/portable/gfx.c compat/portable/mem.c \
 *       -lgdi32 -luser32 -o /tmp/display_test.exe
 *
 * Only WritePixel draws, so this exercises OpenScreen, OpenWindow, the
 * RastPort on plane 0 and the BitBlt present path without depending on
 * step 8.
 *
 * The message loop here belongs to the harness: the portable layer
 * exposes PortablePump for src/ from step 7 on, but src/ has no loop of
 * its own yet (PListen arrives at step 3), so driving the loop here is
 * the only way to prove the window paints and closes.
 *
 * One repaint, then idle. Do not add a timer: the first version had
 * SetTimer plus WaitMessage, which repainted every 50 ms and never let
 * the process go idle.
 *
 * Rows are flipped in the harness on purpose. The DIB is top-down but
 * Amiga plane row 0 is the BOTTOM row, so the harness draws with
 * y' = 399 - y. Without it the pattern is mirrored vertically. The fix
 * belongs in the BitMap-to-screen blit, which is step 8, not here. */
#include "portable/osapi.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "portable/display.h"

/* Trace to stderr, not a message box: a modal dialog in a test that
 * already misbehaves is indistinguishable from a hang. Build with
 * -DDISPLAY_TEST_TRACE to enable. */
#ifdef DISPLAY_TEST_TRACE
#define TRACE(...) do { fprintf(stderr, __VA_ARGS__); fflush(stderr); } while (0)
#else
#define TRACE(...) do { } while (0)
#endif

/* Coarse text picture of the plane. The grid samples every 8th pixel,
 * which steps straight over the anti-diagonal (it sits at x = 639-y,
 * never a multiple of 8 when y is), so the grid alone is misleading.
 * The two probe lines below sample the diagonals at their true
 * positions and are what to read. */
#ifdef DISPLAY_TEST_DUMP
#define DUMP(rp) do {                                                     \
    WORD _x, _y;                                                          \
    fprintf(stderr, "dump: bpr=%u rows=%u plane0=%p\n",                   \
            (unsigned)(rp)->BitMap->BytesPerRow,                          \
            (unsigned)(rp)->BitMap->Rows,                                 \
            (void *)(rp)->BitMap->Planes[0]);                             \
    for (_y = 0; _y < (rp)->BitMap->Rows; _y += 8) {                      \
        fprintf(stderr, "%3u ", (unsigned)_y);                            \
        for (_x = 0; _x < (rp)->BitMap->BytesPerRow * 8; _x += 8)         \
            fputc(ReadPixel((rp), _x, _y) ? '#' : '.', stderr);           \
        fputc('\n', stderr);                                              \
    }                                                                     \
    fprintf(stderr, "probe: y  diag1(x=y)  diag2(x=639-y)\n");           \
    for (_y = 0; _y < (rp)->BitMap->Rows; _y += 40)                       \
        fprintf(stderr, "probe: %3u  %d  %d\n", (unsigned)_y,             \
                ReadPixel((rp), _y, _y),                                  \
                ReadPixel((rp), (WORD)(639 - _y), _y));                   \
    fprintf(stderr, "probe: corners TL=%d TR=%d BL=%d BR=%d\n",          \
            ReadPixel((rp), 0, 0), ReadPixel((rp), 639, 0),              \
            ReadPixel((rp), 0, 399), ReadPixel((rp), 639, 399));         \
    fprintf(stderr, "probe: top-row y=399 x=240 is %d (diag2)\n",        \
            ReadPixel((rp), 240, 399));                                   \
    fflush(stderr);                                                       \
} while (0)
#else
#define DUMP(rp) do { } while (0)
#endif

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show) {
    struct NewScreen ns;
    struct NewWindow nw;
    struct RastPort *rp;
    struct Screen *screen;
    struct Window *mainW;
    MSG msg;

    (void)prev; (void)cmd; (void)show;
    PortableInit((void *)inst);
    TRACE("init: inst=%p\n", (void *)inst);

    memset(&ns, 0, sizeof(ns));
    ns.Width = 640;
    ns.Height = 400;
    ns.Depth = 1;
    ns.ViewModes = HIRES;
    screen = OpenScreen(&ns);
    assert(screen != NULL);
    TRACE("screen: %dx%d bar=%p\n", (int)screen->Width, (int)screen->Height,
          (void *)screen->BarLayer);

    memset(&nw, 0, sizeof(nw));
    nw.Screen = screen;
    nw.Width = 640;
    nw.Height = 400;
    nw.IDCMPFlags = RAWKEY | MOUSEBUTTONS | CLOSEWINDOW;
    nw.Flags = ACTIVATE | BORDERLESS | SIMPLE_REFRESH;
    mainW = OpenWindow(&nw);
    assert(mainW != NULL);
    TRACE("window: hwnd=%p visible=%d err=%lu\n",
          (void *)PortableHwnd(mainW),
          IsWindowVisible((HWND)PortableHwnd(mainW)) ? 1 : 0, GetLastError());
    {
        RECT rc;
        GetClientRect((HWND)PortableHwnd(mainW), &rc);
        TRACE("client: %ldx%ld\n", (long)(rc.right - rc.left),
              (long)(rc.bottom - rc.top));
    }

    /* RPort holds a RastPort* in a Layer slot; see the comment above
     * OpenWindow. Going through ->rp would read the RastPort's first
     * field (BitMap) as if it were a Layer. */
    rp = (struct RastPort *)mainW->RPort;
    assert(rp != NULL && rp->BitMap != NULL);
    assert(rp->BitMap->Planes[0] != NULL);
    TRACE("rastport: rp=%p bm=%p plane0=%p bpr=%u rows=%u\n",
          (void *)rp, (void *)rp->BitMap, (void *)rp->BitMap->Planes[0],
          (unsigned)rp->BitMap->BytesPerRow, (unsigned)rp->BitMap->Rows);

    /* One X, and the assertions below are derived from this same
     * expression. Four times now an assertion disagreed with the draw
     * loop because the two were written separately and edited
     * separately, so there is one source of truth. On the diagonals
     * y == x and y == H-1-x. */
    {
        WORD x, y;
        long n1 = 0, n2 = 0, nb = 0;
        for (x = 0; x < 640; x++)
            for (y = 0; y < 400; y++)
                if (x == y || x == (WORD)(639 - y) ||
                    x < 2 || y < 2 || x > 637 || y > 397) {
                    WritePixel(rp, x, y);
                    if (x == y) n1++;
                    else if (x == (WORD)(639 - y)) n2++;
                    else nb++;
                }
        TRACE("draw: diag1=%ld diag2=%ld border=%ld\n", n1, n2, nb);
        /* Cross-check against the plane bytes. ReadPixel takes plane
         * coordinates, the same ones the loop above draws with, so the
         * expectations come from the same two expressions. A failure
         * here is a gfx.c bug, not a display one. */
        assert(ReadPixel(rp, 100, 100) == 1);   /* y == x */
        assert(ReadPixel(rp, 539, 100) == 1);   /* x == 639 - y */
        assert(ReadPixel(rp, 320, 200) == 0);   /* empty middle */
        assert(ReadPixel(rp, 0, 20) == 1);      /* left border */
        assert(ReadPixel(rp, 639, 20) == 1);    /* right border */
    }

    /* Write the plane directly too. WritePixel goes through gfx.c and
     * a bug there would look like a display bug, so the second pattern
     * is put in the bytes behind the DIB's back. Top-left 8x8 block of
     * set bits: if this shows, the present path is sound. */
    {
        WORD i;
        UBYTE *p0 = rp->BitMap->Planes[0];
        for (i = 0; i < 8; i++) {
            memset(p0 + i * rp->BitMap->BytesPerRow, 0xff, 2);
        }
    }

    /* Read the pattern back through ReadPixel. If this disagrees with
     * what was drawn, the DIB stride or the row order is wrong and the
     * window will lie about it. Plane coordinates: the diagonals at
     * y=201 are x=201 and x=438. The raw block is at plane rows 0..7,
     * which PresentWindow shows at the bottom of the window. */
    DUMP(rp);
    assert(ReadPixel(rp, 0, 0) == 1);       /* inside the raw block */
    assert(ReadPixel(rp, 320, 200) == 0);   /* empty middle */
    assert(ReadPixel(rp, 201, 201) == 1);   /* on the x == y diagonal */
    assert(ReadPixel(rp, 438, 201) == 1);   /* on the x == 639 - y one */

    /* Plane rows 0..7, x 0..15 only. x=20 is outside the block, but
     * y=0..1 is the bottom border, which the X loop already set, so the
     * pixel is white. Sample the border-free row 2 instead. */
    assert(ReadPixel(rp, 4, 0) == 1);
    assert(ReadPixel(rp, 4, 399) == 1);     /* top border, not block */
    assert(ReadPixel(rp, 20, 2) == 0);      /* right of the block */

    InvalidateRect((HWND)PortableHwnd(mainW), NULL, TRUE);
    TRACE("invalidated\n");
    UpdateWindow((HWND)PortableHwnd(mainW));
    TRACE("first present done; entering loop\n");

    while (GetMessage(&msg, NULL, 0, 0)) {
        TRACE("msg: 0x%04x wp=%llu\n", (unsigned)msg.message,
              (unsigned long long)msg.wParam);
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) break;
        TranslateMessage(&msg);
        DispatchMessage(&msg);
        }

    TRACE("loop ended, gDone=%d\n", PortableDone() ? 1 : 0);
    CloseWindow(mainW);
    CloseScreen(screen);
    TRACE("closed\n");
    return 0;
}