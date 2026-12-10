/* Portable layer, seam S6: exec. Host implementation.
 *
 * Three independent things live here because src/ reaches all three
 * through one header: libraries, devices, and the timer device that is
 * the only device v1 implements.
 *
 * The timer is the part that matters. src/ does not poll it and does not
 * read a clock: it blocks in Wait() on the signal bit of the request's
 * own reply port (src/pane.c:320, src/reqcom.c:49), and TimerSigBit
 * reads that bit straight out of mp_SigBit. So arming a timer is
 * remembering which port to signal, and firing is PortableSignal on that
 * port's bit. No thread, no new blocking primitive, and step 3's rule
 * that one thread owns the message queue is untouched.
 *
 * The tick itself comes from WM_TIMER, which the window procedure in
 * display.c will forward to PortableTimerTick. Until step 7 wires that,
 * a test calls PortableTimerTick directly, which is the same code path.
 *
 * No Win32 type appears in portable/exec.h: hostcheck force-includes
 * amiga-stubs.h into every src/ file without windows.h. The handles stay
 * in this file, behind void *. */
#include "portable/osapi.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <exec/types.h>
#include <amiga-stubs.h>
#include "portable/input.h"
#include "portable/exec.h"

/* ---- libraries ---- */

/* src/ compares the value to NULL and passes it back to CloseLibrary
 * (src/dpinit.c:75, src/fontinit.c:72). A small integer is what it was
 * written against, so the table hands one out and the name is kept for
 * the error message. Index 0 is reserved so that a valid base is never
 * 0, which is what src/ reads as failure. */
#define MAX_LIBS 8
struct LibRec { char name[32]; BOOL used; };
static struct LibRec gLibs[MAX_LIBS];
static int gLibsStarted = 0;

static void StartLibs(void) {
    if (!gLibsStarted) {
        memset(gLibs, 0, sizeof(gLibs));
        gLibsStarted = 1;
    }
}

LONG OpenLibrary(const char *name, LONG version) {
    int i;
    StartLibs();
    (void)version;   /* v1 has one version of everything */
    if (name == NULL) return 0;
    for (i = 1; i < MAX_LIBS; i++) {
        if (gLibs[i].used && strcmp(gLibs[i].name, name) == 0)
            return (LONG)i;   /* already open: same base, as on the Amiga */
    }
    for (i = 1; i < MAX_LIBS; i++) {
        if (!gLibs[i].used) {
            gLibs[i].used = 1;
            strncpy(gLibs[i].name, name, sizeof(gLibs[i].name) - 1);
            gLibs[i].name[sizeof(gLibs[i].name) - 1] = '\0';
            return (LONG)i;
        }
    }
    return 0;
}

void CloseLibrary(LONG libBase) {
    StartLibs();
    /* src/ closes the same base more than once on some exit paths
     * (src/dpinit.c:97 and :314 both close GfxBase), so a base that is
     * already free is not an error. The Amiga would have crashed; the
     * host does not, because a crash on the way out loses the exit code
     * that says whether the run was clean. */
    if (libBase > 0 && libBase < MAX_LIBS && gLibs[libBase].used) {
        gLibs[libBase].used = 0;
        gLibs[libBase].name[0] = '\0';
    }
}

/* ---- devices ---- */

#define MAX_REQS 8
struct ReqRec {
    void *ioRequest;
    LONG  unit;
    BOOL  used;
    BOOL  armed;      /* TR_ADDREQUEST received, waiting for the tick */
    struct timeval tv;
    unsigned long dueTick; /* GetTickCount deadline; 0 = test-injected */
};
static struct ReqRec gReqs[MAX_REQS];
static int gStarted = 0;

static void Start(void) {
    if (!gStarted) {
        memset(gReqs, 0, sizeof(gReqs));
        gStarted = 1;
    }
}

/* The device name is the Amiga one, "timer.device". src/print.c asks
 * for "printer.device", which is a confirmed v1 cut: the open fails and
 * print.c reports it and returns, so nothing draws to a printer and
 * nothing faults. */
static int DeviceKind(const char *name) {
    if (name == NULL) return DEV_OTHER;
    if (strcmp(name, "timer.device") == 0)   return DEV_TIMER;
    if (strcmp(name, "printer.device") == 0) return DEV_PRINTER;
    return DEV_OTHER;
}

LONG OpenDevice(const char *name, LONG unit, void *ioRequest, LONG flags) {
    int i, kind;
    Start();
    (void)flags;
    if (ioRequest == NULL) return DEV_OPEN_NOMEM;
    kind = DeviceKind(name);
    if (kind == DEV_PRINTER) {
        /* v1 cut. src/print.c:31 prints the error and returns. */
        return DEV_OPEN_UNKNOWN;
    }
    if (kind != DEV_TIMER) return DEV_OPEN_UNKNOWN;

    /* The request is the caller's, as on the Amiga; the host only
     * remembers it. A request may be opened twice (src/reqcom.c calls
     * InitTimer on a struct that outlives the call), so an existing
     * entry for the same request is reused rather than leaked. */
    for (i = 1; i < MAX_REQS; i++) {
        if (gReqs[i].used && gReqs[i].ioRequest == ioRequest) {
            gReqs[i].unit = unit;
            return DEV_OPEN_OK;
        }
    }
    for (i = 1; i < MAX_REQS; i++) {
        if (!gReqs[i].used) {
            gReqs[i].used = 1;
            gReqs[i].ioRequest = ioRequest;
            gReqs[i].unit = unit;
            gReqs[i].armed = FALSE;
            memset(&gReqs[i].tv, 0, sizeof(gReqs[i].tv));
            return DEV_OPEN_OK;
        }
    }
    return DEV_OPEN_NOMEM;
}

LONG CloseDevice(void *ioRequest) {
    int i;
    Start();
    /* src/timer.c never calls CloseDevice: KillTimer only deletes the
     * port (src/timer.c:47). So this is reached from src/print.c:52
     * only, on the cut path, and from nowhere else in v1. */
    if (ioRequest == NULL) return DEV_OPEN_NOMEM;
    for (i = 1; i < MAX_REQS; i++) {
        if (gReqs[i].used && gReqs[i].ioRequest == ioRequest) {
            memset(&gReqs[i], 0, sizeof(gReqs[i]));
            return DEV_OPEN_OK;
        }
    }
    return DEV_OPEN_UNKNOWN;
}

/* Find the request record, or NULL. Every entry point goes through this
 * so that a request the host never opened is a clean failure rather than
 * a write through a bad index. */
static struct ReqRec *FindReq(void *ioRequest) {
    int i;
    if (ioRequest == NULL) return NULL;
    for (i = 1; i < MAX_REQS; i++)
        if (gReqs[i].used && gReqs[i].ioRequest == ioRequest)
            return &gReqs[i];
    return NULL;
}

/* SendIO and DoIO differ only in whether the caller waits. Neither
 * waits here: the tick arrives through Wait(), so both arm the request
 * and return. src/ uses SendIO for the timer (src/timer.c:42) and DoIO
 * for the printer, which never gets this far. */
static void ArmRequest(void *ioRequest) {
    struct ReqRec *r = FindReq(ioRequest);
    struct timerequest *tr = (struct timerequest *)ioRequest;
    if (r == NULL) return;
    if (tr == NULL) return;
    r->tv = tr->tr_time;
    r->dueTick = GetTickCount() + (unsigned long)tr->tr_time.tv_secs * 1000UL
               + (unsigned long)(tr->tr_time.tv_micro / 1000);
    r->armed = TRUE;
}

void SendIO(void *ioRequest) { ArmRequest(ioRequest); }

LONG DoIO(void *ioRequest) {
    Start();
    if (FindReq(ioRequest) == NULL) return DEV_OPEN_UNKNOWN;
    ArmRequest(ioRequest);
    return DEV_OPEN_OK;
}

/* ---- the tick ---- */

void PortableTimerTick(void) {
    int i;
    Start();
    for (i = 1; i < MAX_REQS; i++) {
        struct MsgPort *port;
        struct timerequest *tr;
        if (!gReqs[i].used || !gReqs[i].armed) continue;
        /* Deadline check: the pump calls this every slice, so a
         * request must not fire before its interval. Tests arm with
         * tv 0..6000us and tick immediately; GetTickCount has ms
         * granularity, so allow dueTick==now (diff 0) through. The
         * subtraction form handles wraparound. */
        if ((long)(GetTickCount() - gReqs[i].dueTick) < 0) continue;
        gReqs[i].armed = FALSE;
        tr = (struct timerequest *)gReqs[i].ioRequest;
        port = tr->tr_node.io_Message.mn_ReplyPort;
        /* The port is the caller's, created by CreatePort in
         * src/timer.c:22. If it is gone the request cannot be signalled
         * and the tick is dropped: src/ re-arms on the next loop, so a
         * dropped tick costs one interval, not the loop. */
        if (port == NULL) continue;
        /* Reply the request's own message, then signal. The Amiga timer
         * puts the request back on the reply port, and GetTimerMsg
         * (src/timer.c:57) is how src/ collects it. Both callers throw
         * the result away -- pane.c:326 even says "no reply ???" -- so
         * nothing depends on the contents, but a NULL here is the wrong
         * shape and would break the first caller that does check.
         *
         * Neither existing call will do:
         *  - PutMsg clears mn_ReplyPort (input.c:273). Right for a
         *    fresh message, wrong here: for an I/O request that field
         *    names the port to signal, so clearing it loses the port
         *    and the request can never be re-armed.
         *  - ReplyMsg recycles the block into the message pool and
         *    memsets it (input.c:307). The request is the caller's
         *    struct, not a pool block, so that would corrupt the pool
         *    and zero the request.
         *
         * So the request is queued on its port by hand. This is the
         * same link PutMsg does, minus the mn_ReplyPort clear. */
        {
            struct List *ml = port->mp_MsgList;
            struct Node *node = (struct Node *)tr;
            node->ln_Succ = (struct Node *)&ml->lh_Head;
            node->ln_Pred = ml->lh_Pred;
            ml->lh_Pred->ln_Succ = node;
            ml->lh_Pred = node;
            if (ml->lh_Head == (struct Node *)&ml->lh_Tail ||
                ml->lh_Head == (struct Node *)&ml->lh_Head)
                ml->lh_Head = node;
        }
        PortableSignal(1UL << port->mp_SigBit);
    }
}

BOOL PortableTimerPending(void) {
    int i;
    Start();
    for (i = 1; i < MAX_REQS; i++)
        if (gReqs[i].used && gReqs[i].armed) return TRUE;
    return FALSE;
}

/* ---- interrupt servers ---- */

BOOL AddIntServer(LONG vector, void *interrupt) {
    /* v1 cut: palette cycling is absent, so no interrupt server is
     * installed. src/ccycle.c:120 is the only caller and it is inside
     * the cut, so this is reached only if that path is revived. */
    (void)vector;
    (void)interrupt;
    return FALSE;
}

void RemIntServer(LONG vector, void *interrupt) {
    (void)vector;
    (void)interrupt;
}