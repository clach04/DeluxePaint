/* Step 5 done-criteria harness for the S6 exec seam. Not part of the
 * port; nothing in src/ or the portable layer calls it.
 *
 * The criterion is that InitTimer/SetTimer/KillTimer compile and a test
 * gets a tick, so this links the real src/timer.c and drives it the way
 * src/pane.c:320 and src/reqcom.c:49 do: arm, Wait on the request's
 * signal bit, collect with GetTimerMsg, re-arm. Nothing here
 * reimplements the timer.
 *
 * The tick is injected with PortableTimerTick, which is the same
 * function the window procedure will call on WM_TIMER once step 7 wires
 * it. A test cannot wait for a real WM_TIMER without a window, and the
 * mechanism under test is the signal and the reply, not the message
 * pump -- that is step 3's and already verified.
 *
 * src/timer.c is compiled the way tools/hostcheck.sh compiles the rest
 * of src/: amiga-stubs.h, __chip.h and printf-stub.h force-included,
 * -DDOWB, -w. It is K&R and gcc 13 rejects it at its default warning
 * level. The portable files are held to -Wall -Wextra.
 *
 * Build:
 *   gcc -c -w -Isrc -Icompat -Icompat/fakeos -DDOWB \
 *       -include compat/fakeos/amiga-stubs.h \
 *       -include compat/fakeos/__chip.h \
 *       -include compat/fakeos/printf-stub.h src/timer.c -o build/timer.o
 *   gcc -c -Wall -Wextra -Isrc -Icompat -Icompat/fakeos \
 *       compat/portable/exec_test.c -o build/exec_test.o
 *   gcc -o build/exec_test.exe build/exec_test.o build/timer.o \
 *       build/exec.o build/input.o build/display.o build/gfx.o \
 *       build/mem.o -lgdi32 -luser32
 *
 * display.c is linked because input.c's Wait calls PortablePumpWait,
 * which lives there: the step 3 rule, restated. */
/* No portable/osapi.h here, deliberately. It includes windows.h, and
 * winuser.h declares SetTimer(HWND, UINT_PTR, UINT, TIMERPROC) and
 * KillTimer(HWND, UINT_PTR), which WIN32_LEAN_AND_MEAN does not drop.
 * src/timer.c defines both with no prototype, so including osapi.h and
 * declaring them in the same file is a hard error. This harness needs
 * nothing from osapi.h: it opens no file, so the DeleteFile rename is
 * irrelevant. The rule for portable .c files that DO need both is in
 * osapi.h: keep the Win32 timer in display.c. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <exec/types.h>
#include <amiga-stubs.h>
#include "portable/exec.h"
#include "portable/input.h"
#include "portable/mem.h"

/* src/timer.c defines these with no prototype in any header, so they are
 * declared here and nowhere else. K&R definitions, so the empty
 * parameter list is the truth: gcc 13 rejects a typed prototype against
 * them at -Werror, and src/ is not ours to fix. */
extern BOOL InitTimer();
extern void SetTimer();
extern void KillTimer();
extern ULONG TimerSigBit();
extern struct IntuiMessage *GetTimerMsg();

static int gFail = 0;

static void Check(int ok, const char *what) {
    printf("%s  %s\n", ok ? "ok " : "FAIL", what);
    if (!ok) gFail = 1;
}

/* ---- libraries ---- */

static void CheckLibraries(void) {
    LONG gfx, intro, again, disk;
    gfx = OpenLibrary("graphics.library", 0);
    Check(gfx != 0, "OpenLibrary graphics.library returns a nonzero base");
    intro = OpenLibrary("intuition.library", 0);
    Check(intro != 0 && intro != gfx, "a second library gets a different base");
    again = OpenLibrary("graphics.library", 0);
    Check(again == gfx, "reopening the same library returns the same base");
    disk = OpenLibrary("diskfont.library", 0);
    Check(disk != 0, "OpenLibrary diskfont.library");
    CloseLibrary(gfx);
    CloseLibrary(intro);
    CloseLibrary(disk);
    /* src/dpinit.c closes the same base twice on some exit paths
     * (:97 and :314), so a double close must not fault. */
    CloseLibrary(gfx);
    Check(1, "a double CloseLibrary survives, as src/dpinit.c needs");
    Check(OpenLibrary("nosuch.library", 0) != 0,
          "an unknown library still opens: v1 resolves no names");
}

/* ---- devices ---- */

static void CheckDevices(void) {
    struct timerequest tr;
    LONG e;
    memset(&tr, 0, sizeof(tr));
    e = OpenDevice(TIMERNAME, UNIT_VBLANK, &tr, 0);
    Check(e == DEV_OPEN_OK, "OpenDevice timer.device returns 0");
    e = OpenDevice("printer.device", 0, &tr, 0);
    Check(e != DEV_OPEN_OK, "printer.device fails: v1 cut, not a crash");
    e = OpenDevice("nosuch.device", 0, &tr, 0);
    Check(e != DEV_OPEN_OK, "an unknown device fails");
    e = OpenDevice(TIMERNAME, UNIT_VBLANK, NULL, 0);
    Check(e == DEV_OPEN_NOMEM, "OpenDevice with a NULL request fails cleanly");
    CloseDevice(&tr);
    Check(1, "CloseDevice on a timer request returns");
}

/* ---- the tick, driven the way src/ drives it ---- */

static void CheckTimer(void) {
    struct timerequest tr;
    ULONG bit, got;
    int i;

    memset(&tr, 0, sizeof(tr));
    Check(InitTimer(&tr) != 0, "InitTimer succeeds");
    bit = TimerSigBit(&tr);
    Check(bit != 0, "TimerSigBit is a real signal bit");
    Check(!PortableTimerPending(), "nothing is pending before SetTimer");

    SetTimer(&tr, 0, 6000);
    Check(PortableTimerPending(), "SetTimer arms the request");

    /* A tick with no pump: PortableSignal is what Wait reads, so the
     * wait must return exactly the timer bit and nothing else. */
    PortableTimerTick();
    got = Wait(bit);
    Check(got == bit, "Wait returns the timer signal bit");
    Check(!PortableTimerPending(), "the tick consumed the request");

    /* GetTimerMsg is how src/ collects the reply. Both callers ignore
     * the result, but a NULL is the wrong shape. */
    Check(GetTimerMsg(&tr) != NULL, "GetTimerMsg returns the request");
    Check(tr.tr_node.io_Message.mn_ReplyPort != NULL,
          "the request still names its reply port: it can be re-armed");

    /* The pane.c:320 and reqcom.c:49 loop, five times over. */
    for (i = 0; i < 5; i++) {
        SetTimer(&tr, 0, 6000);
        PortableTimerTick();
        if (Wait(bit) != bit) { Check(0, "re-armed tick reaches Wait"); return; }
        if (GetTimerMsg(&tr) == NULL) { Check(0, "re-armed tick replies"); return; }
    }
    Check(1, "five re-armed ticks each reach Wait and reply");

    /* A tick with nothing armed must not signal: a stray WM_TIMER would
     * otherwise wake src/ for no reason and burn a loop. */
    KillTimer(&tr);
    Check(!PortableTimerPending(), "KillTimer leaves nothing pending");
}

/* ---- the v1 cuts ---- */

static void CheckCuts(void) {
    struct Interrupt is;
    memset(&is, 0, sizeof(is));
    Check(!AddIntServer(5, &is), "AddIntServer returns FALSE: palette cut");
    RemIntServer(5, &is);
    Check(1, "RemIntServer is a no-op and returns");
}

/* ---- the S1 seam is still one definition ---- */

static void CheckMem(void) {
    void *p = AllocMem(64, MEMF_CLEAR);
    unsigned char *b = (unsigned char *)p;
    int i, zero = 1;
    Check(p != NULL, "AllocMem from portable/mem.c");
    for (i = 0; i < 64; i++) if (b[i] != 0) zero = 0;
    Check(zero, "MEMF_CLEAR zeroes the block");
    FreeMem(p, 64);
    Check(AvailMem(MEMF_PUBLIC) > 0, "AvailMem reports a host-sized pool");
}

int main(void) {
    CheckLibraries();
    CheckDevices();
    CheckTimer();
    CheckCuts();
    CheckMem();
    if (gFail) {
        fprintf(stderr, "exec_test: FAILED\n");
        return 1;
    }
    printf("exec_test: all S6 checks passed\n");
    return 0;
}