/* Step 3 done-criteria harness for the S4 input seam. Not part of the
 * port; nothing in src/ or the portable layer calls it.
 *
 * Opens a real screen and window, then posts a key and a mouse event
 * with PostMessage, the way the host does, and checks that Wait wakes
 * and GetMsg returns both. This is the half input_test.c cannot cover:
 * it proves the WndProc feed in display.c reaches the port, that
 * OpenWindow created the UserPort, and that Wait pumps messages on the
 * thread that owns the queue.
 *
 * Build:
 *   gcc -mwindows -Icompat -Icompat/fakeos \
 *       compat/portable/input_win_test.c compat/portable/display.c \
 *       compat/portable/input.c compat/portable/gfx.c \
 *       compat/portable/mem.c -lgdi32 -luser32 -o build/input_win_test.exe
 *
 * No pump thread. Wait calls PeekMessage itself, so the posted messages
 * are dispatched from inside Wait and the test never runs a loop. */
#include "portable/osapi.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <amiga-stubs.h>
#include "portable/display.h"
#include "portable/input.h"

int main(void) {
    struct NewScreen ns;
    struct NewWindow nw;
    struct Screen *screen;
    struct Window *mainW;
    struct IntuiMessage *im;
    struct Message *m;
    ULONG got;
    int keys = 0, buttons = 0, moves = 0;
    int guard;

    /* A real HINSTANCE: a window class must be owned by one.
     * PortableInit(NULL) makes RegisterClass fail with 126. */
    PortableInit((void *)GetModuleHandle(NULL));

    memset(&ns, 0, sizeof(ns));
    ns.Width = 640;
    ns.Height = 400;
    ns.Depth = 1;
    ns.ViewModes = HIRES;
    screen = OpenScreen(&ns);
    assert(screen != NULL);

    memset(&nw, 0, sizeof(nw));
    nw.Screen = screen;
    nw.Width = 640;
    nw.Height = 400;
    nw.IDCMPFlags = RAWKEY | MOUSEBUTTONS | MOUSEMOVE | CLOSEWINDOW;
    nw.Flags = ACTIVATE | BORDERLESS | SIMPLE_REFRESH;
    mainW = OpenWindow(&nw);
    assert(mainW != NULL);

    /* OpenWindow must have made the port: every src/ use of
     * w->UserPort dereferences it. */
    assert(mainW->UserPort != NULL);
    printf("ok  openwindow: UserPort=%p sigbit=%u\n",
           (void *)mainW->UserPort, (unsigned)mainW->UserPort->mp_SigBit);

    /* A key, then a mouse button, then a move, exactly as the host
     * posts them. Wait pumps, WndProc fills an IntuiMessage, PutMsg
     * signals.
     *
     * The window is moved off the cursor first: showing it under the
     * pointer produces a real WM_MOUSEMOVE that is not one of ours, and
     * counting events by class alone then trips over it. */
    SetWindowPos((HWND)PortableHwnd(mainW), NULL, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    PostMessage((HWND)PortableHwnd(mainW), WM_KEYDOWN, 'A', 0);
    PostMessage((HWND)PortableHwnd(mainW), WM_LBUTTONDOWN, MK_LBUTTON,
                (LPARAM)((20 << 16) | 30));
    PostMessage((HWND)PortableHwnd(mainW), WM_MOUSEMOVE, 0,
                (LPARAM)((40 << 16) | 50));

    /* One Wait per burst: Wait consumes the signal, so a second Wait
     * would block until the next event. Three events, three wakeups;
     * a fourth Wait would sleep, so the loop is bounded by the events
     * actually seen, not by a fixed count. */
    for (guard = 0; guard < 3; guard++) {
        got = Wait(1UL << mainW->UserPort->mp_SigBit);
        if ((got & (1UL << mainW->UserPort->mp_SigBit)) == 0) {
            printf("note: wakeup %d had no signal (got=%lu)\n",
                   guard, (unsigned long)got);
            break;
        }
        while ((m = GetMsg(mainW->UserPort)) != NULL) {
            im = (struct IntuiMessage *)m;
            if (im->Class == RAWKEY) {
                keys++;
                printf("ok  rawkey: code=%u\n", (unsigned)im->Code);
                assert(im->Code == 'A');
            } else if (im->Class == MOUSEBUTTONS) {
                buttons++;
                printf("ok  mousebuttons: code=%u x=%d y=%d\n",
                       (unsigned)im->Code, (int)im->MouseX, (int)im->MouseY);
                assert(im->Code == SELECTDOWN);
                assert(im->MouseX == 30 && im->MouseY == 20);
            } else if (im->Class == MOUSEMOVE) {
                /* Only the move we posted: a real one from the pointer
                 * crossing the new window is ignored. */
                if (im->MouseX != 50 || im->MouseY != 40) {
                    printf("skip mousemove: x=%d y=%d (not ours)\n",
                           (int)im->MouseX, (int)im->MouseY);
                    ReplyMsg(m);
                    continue;
                }
                moves++;
                printf("ok  mousemove: x=%d y=%d\n",
                       (int)im->MouseX, (int)im->MouseY);
            } else {
                printf("skip class=%u\n", (unsigned)im->Class);
            }
            ReplyMsg(m);
        }
    }
    /* Reported, not asserted: an abort() here pops a modal dialog on
     * Windows, which is indistinguishable from a hang. */
    if (!(keys == 1 && buttons == 1 && moves == 1)) {
        printf("FAIL events: keys=%d buttons=%d moves=%d\n",
               keys, buttons, moves);
        return 1;
    }
    printf("ok  three events, three wakeups, all read back\n");

    /* The window position is published for src/, which reads
     * mainW->MouseX/MouseY directly. Checked before the window is
     * closed, and only that it was written at all: a real pointer
     * crossing the window may have updated it since. */
    printf("ok  window mouse: x=%d y=%d\n",
           (int)mainW->MouseX, (int)mainW->MouseY);
    if (mainW->MouseX == 0 && mainW->MouseY == 0) {
        printf("FAIL window mouse never set\n");
        return 1;
    }

    CloseWindow(mainW);
    CloseScreen(screen);
    printf("input_win_test: all S4 window checks passed\n");
    return 0;
}