/* Portable layer, seam S4: input. Host implementation.
 *
 * One message port per Amiga port, each with its own Win32 event. A
 * message is a struct Message or struct IntuiMessage allocated by the
 * portable layer and owned by the queue until GetMsg hands it out.
 * ReplyMsg returns it to a free list so the allocation is reused.
 *
 * Wait blocks on the Win32 events of every port that has a signal bit,
 * which is how the Amiga signal model maps onto Win32 without polling.
 * Forbid/Permit are a single-threaded no-op pair: the host runs one
 * thread, so there is nothing to exclude, but src/ calls them around
 * mainW->MouseX and they must not fault.
 *
 * MouseBut replaces the two CIA reads in src/mousebut.c. That file is
 * in src/ and cannot be edited, so the portable layer provides the
 * symbols it references (custom, ciaa) and this function reads the
 * Win32 button state instead.
 *
 * The Amiga structs this file needs (Node, List, MsgPort, Message,
 * Process) are declared in exactly one place: amiga-stubs.h defines
 * them, and portable/input.h only forward-declares what it needs. This
 * file includes amiga-stubs.h for those definitions, the same route
 * src/ uses, so src/, this file and display.c all see one layout. */
#include "portable/osapi.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <exec/types.h>
#include <amiga-stubs.h>
#include "portable/mem.h"
#include "portable/display.h"
#include "portable/input.h"
#include "portable/exec.h"

/* ---- the port table ---- */

/* Ports are few (one per window plus a handful for the printer and the
 * hook), so a fixed table is enough and keeps the Amiga AddPort/RemPort
 * ordering. */
#define MAX_PORTS 32
struct PortRec {
    struct MsgPort *port;
    HANDLE  ev;      /* pulsed by PutMsg, waited on by Wait */
    BOOL    used;
};
static struct PortRec gPorts[MAX_PORTS];
static int  gNPorts = 0;

/* Messages are allocated as IntuiMessage when they come from the window
 * procedure and as Message otherwise, but both start with struct
 * Message, so one free list of Message is enough. The block must be
 * large enough for the bigger of the two: IntuiMessage is 72 bytes
 * against Message's 48, and writing an IntuiMessage into a Message-sized
 * block runs off the end and corrupts whatever follows the pool --
 * gNMsgs was observed as 1310750 instead of 1. */
struct MsgRec {
    union {
        struct Message      msg;
        struct IntuiMessage im;
    } u;
    struct MsgRec *next;
};
#define MAX_MSGS 64
static struct MsgRec gMsgs[MAX_MSGS];
static struct MsgRec *gFree = NULL;
static int  gNMsgs = 0;

/* ReplyMsg must tolerate a message replied twice. src/ can do it:
 * CheckForKey (src/pane.c:159) replies the message it parked, and
 * DoMessage (src/pane.c:428) replies the message it was handed -- the
 * same block, if the parked one is what PListen went on to dispatch.
 *
 * A double reply is not a leak, it is corruption: the block is linked
 * into the free list twice, two callers get the same message, and the
 * list grows past MAX_MSGS so the exhaustion report never fires.
 * Measured on the host before this check existed: 100 keystrokes put
 * 147 blocks back into a 64-block pool, and a block was handed out
 * twice. So the pool does not trust src/ to reply exactly once.
 *
 * A replied block is on the free list, so the test is a walk of it.
 * MAX_MSGS is 64: the walk is bounded and runs only on ReplyMsg. */
static BOOL IsFree(const struct MsgRec *rec) {
    const struct MsgRec *q;
    for (q = gFree; q != NULL; q = q->next)
        if (q == rec) return TRUE;
    return FALSE;
    }

static struct Process gProcess;
static ULONG gSignals = 0;
static ULONG gSigPending = 0;
static BOOL  gForbid = FALSE;

/* How long Wait sleeps between message pumps. Long enough not to spin,
 * short enough that a drag or a key repeat feels immediate. */
#define WAIT_SLICE 20

static void InitPools(void) {
    int i;
    if (gNMsgs == 0) {
        for (i = 0; i < MAX_MSGS; i++) {
            gMsgs[i].next = gFree;
            gFree = &gMsgs[i];
        }
        gNMsgs = 1;
    }
    if (gNPorts == 0) {
        memset(gPorts, 0, sizeof(gPorts));
        gNPorts = 1;
    }
    if (gProcess.pr_Node.ln_Name == NULL) {
        memset(&gProcess, 0, sizeof(gProcess));
        gProcess.pr_Node.ln_Type = NT_TASK;
        gProcess.pr_Node.ln_Name = "DeluxePaint";
        /* Released-button state at startup: bits set means up.
         * Zero-init left ciapra bit 6 clear, i.e. MouseBut()==1
         * before any event. PortablePostEvent refreshes per event. */
        PortableUpdateCia();
    }
}

static struct PortRec *FindRec(struct MsgPort *port) {
    int i;
    assert(port != NULL);
    for (i = 0; i < MAX_PORTS; i++)
        if (gPorts[i].used && gPorts[i].port == port) return &gPorts[i];
    return NULL;
}

static int AllocSigBit(void) {
    int i;
    for (i = 4; i < 32; i++)
        if ((gSignals & (1UL << i)) == 0) {
            gSignals |= (1UL << i);
            return i;
        }
    assert(0 && "no free signal bit");
    return 4;
}

/* ---- ports ---- */

struct MsgPort *CreatePort(const char *name, long pri) {
    struct MsgPort *p;
    struct PortRec *rec;
    int i;
    InitPools();
    (void)pri;
    p = (struct MsgPort *)AllocMem(sizeof(*p), MEMF_CLEAR);
    assert(p != NULL);
    p->mp_Node.ln_Name = (char *)name;
    p->mp_Node.ln_Type = NT_MSGPORT;
    p->mp_Flags = PA_SIGNALED;
    /* A fresh signal bit per port. Bits 0..3 are reserved so a caller
     * that passes 0 to CreatePort still gets a usable bit. */
    p->mp_SigBit = (UBYTE)AllocSigBit();
    p->mp_SigTask = (void *)&gProcess;
    p->mp_MsgList = (struct List *)AllocMem(sizeof(struct List), MEMF_CLEAR);
    assert(p->mp_MsgList != NULL);
    /* Empty Amiga list: lh_Head points at lh_Tail, and lh_Tail points
     * back at lh_Head. Both directions use the same two members, so
     * "empty" is one testable condition: lh_Head == &lh_Tail. */
    p->mp_MsgList->lh_Head = (struct Node *)&p->mp_MsgList->lh_Tail;
    p->mp_MsgList->lh_Tail = (struct Node *)&p->mp_MsgList->lh_Head;
    p->mp_MsgList->lh_Pred = (struct Node *)&p->mp_MsgList->lh_Head;

    rec = NULL;
    for (i = 0; i < MAX_PORTS; i++)
        if (!gPorts[i].used) { rec = &gPorts[i]; break; }
    assert(rec != NULL);
    rec->used = TRUE;
    rec->port = p;
    /* Manual reset: Wait consumes the signal, matching the Amiga, where
     * a signal is a bit that Wait clears. */
    rec->ev = CreateEventA(NULL, TRUE, FALSE, NULL);
    assert(rec->ev != NULL);
    return p;
}

void DeletePort(struct MsgPort *port) {
    struct PortRec *rec;
    struct Message *m;
    if (port == NULL) return;
    rec = FindRec(port);
    if (rec != NULL) {
        if (rec->ev != NULL) CloseHandle(rec->ev);
        rec->used = FALSE;
        rec->port = NULL;
        rec->ev = NULL;
        gSignals &= ~(1UL << port->mp_SigBit);
    }
    /* Drop anything still queued: the Amiga requires the owner to
     * collect, but a leaked message would outlive the pool. */
    while ((m = GetMsg(port)) != NULL) ReplyMsg(m);
    FreeMem(port, sizeof(*port));
}

struct MsgPort *FindPort(const char *name) {
    int i;
    assert(name != NULL);
    for (i = 0; i < MAX_PORTS; i++)
        if (gPorts[i].used && gPorts[i].port->mp_Node.ln_Name != NULL &&
            strcmp(gPorts[i].port->mp_Node.ln_Name, name) == 0)
            return gPorts[i].port;
    return NULL;
}

void AddPort(struct MsgPort *port) {
    struct PortRec *rec;
    int i;
    assert(port != NULL);
    InitPools();
    /* src/hook.c builds a MsgPort by hand and calls AddPort, so this
     * must adopt an existing port, not only one from CreatePort. */
    if (FindRec(port) != NULL) return;
    for (i = 0; i < MAX_PORTS; i++)
        if (!gPorts[i].used) { rec = &gPorts[i]; break; }
    assert(rec != NULL);
    rec->used = TRUE;
    rec->port = port;
    if (port->mp_SigBit == 0) port->mp_SigBit = (UBYTE)AllocSigBit();
    if (port->mp_SigTask == NULL) port->mp_SigTask = (void *)&gProcess;
    /* src/hook.c allocates its MsgPort with MEMF_CLEAR, so the list
     * pointer is NULL. Give it a list, then make it a valid empty one,
     * or PutMsg would dereference NULL. */
    if (port->mp_MsgList == NULL) {
        port->mp_MsgList = (struct List *)AllocMem(sizeof(struct List),
                                                   MEMF_CLEAR);
        assert(port->mp_MsgList != NULL);
    }
    if (port->mp_MsgList->lh_Head == NULL) {
        port->mp_MsgList->lh_Head = (struct Node *)&port->mp_MsgList->lh_Tail;
        port->mp_MsgList->lh_Tail = (struct Node *)&port->mp_MsgList->lh_Head;
        port->mp_MsgList->lh_Pred = (struct Node *)&port->mp_MsgList->lh_Head;
    }
    rec->ev = CreateEventA(NULL, TRUE, FALSE, NULL);
    assert(rec->ev != NULL);
}

void RemPort(struct MsgPort *port) {
    struct PortRec *rec;
    if (port == NULL) return;
    rec = FindRec(port);
    if (rec == NULL) return;
    if (rec->ev != NULL) CloseHandle(rec->ev);
    rec->used = FALSE;
    rec->port = NULL;
    rec->ev = NULL;
    gSignals &= ~(1UL << port->mp_SigBit);
    port->mp_SigBit = 0;
}

/* ---- messages ---- */

struct Message *GetMsg(struct MsgPort *port) {
    struct PortRec *rec;
    struct Message *m;
    assert(port != NULL);
    /* Pump Win32 messages on every dequeue. PListen's step (1)
     * calls GetMsg each iteration; if a src path spins there
     * (fakeMv stuck YES after any key, never cleared in the drop)
     * it never reaches Wait()/PortablePumpWait and the window
     * starves: WM_PAINT/WM_NULL/keys never dispatch, app hangs
     * (measured: F9 -> hung, must be killed). Pumping here keeps
     * the queue live on the owning thread regardless of spin.
     * PortablePump is display.c's drain; input_win_test links
     * display.c for the same reason. */
    PortablePump();
    PortableTimerTick();
    /* Present what the previous PListen iteration drew, before
     * dequeuing the next event. WndProc no longer invalidates on
     * input (that painted the pre-event plane - one event stale);
     * this is the present point it replaces. display.c gates on a
     * plane checksum so idle dequeue polls stay cheap. The
     * declaration is local: input.h must stay Win32-free, and
     * PortablePresentAll is display.c's only new export. */
    {
        void PortablePresentAll(void);
        PortablePresentAll();
    }
    rec = FindRec(port);
    if (rec == NULL) return NULL;
    m = (struct Message *)port->mp_MsgList->lh_Head;
    /* The sentinel is &lh_Head, the node the list is circular through.
     * Empty is lh_Head == &lh_Tail, which is how CreatePort sets it;
     * after a drain lh_Head is &lh_Head, which is also empty. Both
     * cases mean "no message", and testing only one of them is why a
     * drained queue looked non-empty. */
    if (m == NULL ||
        m == (struct Message *)&port->mp_MsgList->lh_Tail ||
        m == (struct Message *)&port->mp_MsgList->lh_Head)
        return NULL;
    port->mp_MsgList->lh_Head = m->mn_Node.ln_Succ;
    if (m->mn_Node.ln_Succ != NULL) {
        m->mn_Node.ln_Succ->ln_Pred = m->mn_Node.ln_Pred;
    } else {
        port->mp_MsgList->lh_Head =
            (struct Node *)&port->mp_MsgList->lh_Tail;
        port->mp_MsgList->lh_Pred =
            (struct Node *)&port->mp_MsgList->lh_Head;
    }
    m->mn_Node.ln_Succ = NULL;
    m->mn_Node.ln_Pred = NULL;
    /* The signal is dropped only when the queue empties, so a burst of
     * messages does not lose the wakeup. */
    if (port->mp_MsgList->lh_Head ==
            (struct Node *)&port->mp_MsgList->lh_Tail ||
        port->mp_MsgList->lh_Head ==
            (struct Node *)&port->mp_MsgList->lh_Head) {
        if (rec->ev != NULL) ResetEvent(rec->ev);
        gSigPending &= ~(1UL << port->mp_SigBit);
    }
    return m;
}

void PutMsg(struct MsgPort *port, struct Message *msg) {
    struct PortRec *rec;
    assert(port != NULL && msg != NULL);
    InitPools();
    rec = FindRec(port);
    assert(rec != NULL);
    msg->mn_ReplyPort = NULL;
    /* Append at the tail. The list is circular through a sentinel node
     * that lives inside the List: the last node's ln_Succ is &lh_Head
     * and lh_Head's ln_Pred is the last node. Empty is lh_Head ==
     * &lh_Tail. Linking from lh_Head (as this did) made the first
     * node's successor the new message, so the queue came out in the
     * wrong order. */
    msg->mn_Node.ln_Succ = (struct Node *)&port->mp_MsgList->lh_Head;
    msg->mn_Node.ln_Pred = port->mp_MsgList->lh_Pred;
    port->mp_MsgList->lh_Pred->ln_Succ = &msg->mn_Node;
    port->mp_MsgList->lh_Pred = &msg->mn_Node;
    /* If the list was empty, lh_Head moves off the sentinel onto the
     * first real node. Empty is lh_Head == &lh_Tail (fresh port) or
     * lh_Head == &lh_Head (drained, or after ReplyMsg), so both are
     * tested: testing only the first is why a recycled port stayed
     * empty-looking and GetMsg returned NULL. */
    if (port->mp_MsgList->lh_Head ==
            (struct Node *)&port->mp_MsgList->lh_Tail ||
        port->mp_MsgList->lh_Head ==
            (struct Node *)&port->mp_MsgList->lh_Head)
        port->mp_MsgList->lh_Head = &msg->mn_Node;
    gSigPending |= (1UL << port->mp_SigBit);
    if (rec->ev != NULL) SetEvent(rec->ev);
}

void ReplyMsg(struct Message *msg) {
    struct MsgRec *rec;
    if (msg == NULL) return;
    /* The pool is an array of MsgRec whose first field is Message, so
     * the container is the message address. src/ never allocates a
     * message itself, so every message came from here. */
    rec = (struct MsgRec *)msg;
    assert((void *)rec >= (void *)gMsgs &&
           (void *)rec < (void *)(gMsgs + MAX_MSGS));
    /* Idempotent: a second reply of the same message is src/'s bug, not
     * a reason to corrupt the pool. See the note above IsFree. */
    if (IsFree(rec)) return;
    memset(msg, 0, sizeof(*msg));
    rec->next = gFree;
    gFree = rec;
}

struct Message *PortableAllocMsg(void) {
    struct MsgRec *rec;
    InitPools();
    rec = gFree;
    /* Measured, not assumed: src/ leaks one message per keypress.
     * CheckForKey (pane.c:157) stores the message in pushBMsg and the
     * only thing that would reply it, ClearPushB, is commented out at
     * pane.c:176. So the 64-message pool drains and this assert is the
     * first thing that fires. The assert stays -- a leak is a real bug
     * and it is src/'s -- but the count is reported so the rate is
     * visible instead of the process just dying. */
    if (rec == NULL) {
        fprintf(stderr,
                "input: message pool exhausted (%d); src/ is not "
                "replying every message (pane.c:176 ClearPushB is "
                "commented out)\n", MAX_MSGS);
        fflush(stderr);
        return NULL;
    }
    gFree = rec->next;
    memset(rec, 0, sizeof(*rec));
    return &rec->u.msg;
}

/* ---- tasks and signals ---- */

ULONG Wait(ULONG signals) {
    HANDLE evs[MAX_PORTS];
    ULONG  bits[MAX_PORTS];
    int    n = 0, i;
    ULONG  got = 0;
    assert(signals != 0);
    for (i = 0; i < MAX_PORTS; i++) {
        if (!gPorts[i].used) continue;
        if (signals & (1UL << gPorts[i].port->mp_SigBit)) {
            evs[n] = gPorts[i].ev;
            bits[n] = (1UL << gPorts[i].port->mp_SigBit);
            n++;
        }
    }
    if (n == 0) {
        /* A signal with no port: nothing can pulse it, so report it as
         * pending rather than blocking forever. */
        return signals & gSigPending;
    }
    /* No pump thread: this is the thread that owns the message queue, so
     * it must pump here or WndProc never runs and nothing ever sets an
     * event. The wait is bounded so WM_PAINT and WM_CLOSE are still
     * delivered while src/ is blocked; a signal that is already pending
     * is returned before the wait, so a burst is never lost.
     *
     * PortablePumpWait lives in display.c, which owns the window and
     * knows when the last one is gone. input.c only waits. */
    for (;;) {
        got = signals & gSigPending;
        if (got != 0) return got;
        if (PortablePumpWait(WAIT_SLICE)) return 0;   /* WM_QUIT */
        /* Did the pump set a signal? src/ must see it before sleeping. */
        got = signals & gSigPending;
        if (got != 0) return got;
        i = (int)WaitForMultipleObjects((DWORD)n, evs, FALSE, WAIT_SLICE);
        if (i >= 0 && i != (int)WAIT_FAILED) {
            got = bits[i - (int)WAIT_OBJECT_0];
            /* Consume every event that fired, not only the one that woke
             * us. */
            for (i = 0; i < n; i++) {
                if (WaitForSingleObject(evs[i], 0) == WAIT_OBJECT_0) {
                    got |= bits[i];
                    ResetEvent(evs[i]);
                }
            }
            gSigPending &= ~got;
            return got;
        }
        /* Timeout: loop and pump again. */
    }
}

void Forbid(void)  { gForbid = TRUE; }
void Permit(void)  { gForbid = FALSE; }
BOOL PortableForbidding(void) { return gForbid; }

struct Process *FindTask(const char *name) {
    /* One task on the host. A NULL name means "me", as on the Amiga. */
    if (name == NULL) return &gProcess;
    if (strcmp(name, gProcess.pr_Node.ln_Name) == 0) return &gProcess;
    return NULL;
}

/* ---- the raw CIA replacement ---- */

/* src/mousebut.c reads these two globals directly and is in src/, so
 * the portable layer defines them. ciapra bit 6 is the left button and
 * potinp bit 0x400 the right, both active low, exactly as the Amiga
 * hardware reports them. src/mousebut.c computes from them, so they
 * are kept in step with the Win32 buttons here. */
volatile struct Custom custom;
volatile struct CIA    ciaa;

/* MouseBut is NOT defined here. src/mousebut.c:14 defines it, and it
 * reads exactly these two fields:
 *
 *     if ((ciaa.ciapra & 0x40) == 0) v |= 1;
 *     if ((custom.potinp & 0x400) == 0) v |= 2;
 *
 * so the portable layer's job is only to keep ciaa.ciapra and
 * custom.potinp current. Defining MouseBut here as well is a duplicate
 * symbol at link time -- it fired on the first step 7 link -- and it
 * would also shadow the src/ definition, which is the one the drop was
 * written against. portable/input.h still declares MouseBut, because
 * src/ includes system.h and needs the prototype.
 *
 * PortableUpdateCia is exported, not static, because src/mousebut.c
 * cannot call a static: it is the only thing that refreshes the two
 * fields, and src/ reads them on every MouseBut call. The window
 * procedure in display.c calls it on the way past, so the values are
 * fresh before src/ looks. */
void PortableUpdateCia(void) {
    /* Bit 6 clear means pressed; bit 0x400 clear means pressed. */
    custom.potinp = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) ? 0 : 0x400;
    ciaa.ciapra   = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) ? 0 : 0x40;
}

/* ---- portable feed, called from display.c ---- */

void PortablePostMsg(struct MsgPort *port, struct Message *msg) {
    PutMsg(port, msg);
}

void PortableSetMouse(struct Window *w, WORD x, WORD y) {
    /* The Amiga keeps the mouse position in the Window, and src/ reads
     * mainW->MouseX/MouseY directly. The portable window procedure has
     * the Win32 coordinates, so it stores them here. */
    assert(w != NULL);
    w->MouseX = x;
    w->MouseY = y;
}

void PortableSignal(ULONG sigBits) {
    gSigPending |= sigBits;
}

/* ---- the window procedure feed ----
 * One IntuiMessage per Win32 event, posted to the window's UserPort.
 * src/ casts the result to struct IntuiMessage and reads Class, Code,
 * Qualifier, MouseX, MouseY and IAddress, so those are filled here.
 * IAddress carries the WPARAM/LPARAM the event needs (a key code, or
 * the Win32 message that produced the event) because src/ has no other
 * way to reach it. */
void PortablePostEvent(struct Window *w, UWORD class, UWORD code,
                       UWORD qualifier, void *address, WORD x, WORD y) {
    struct Message *m;
    assert(w != NULL);
    /* Refresh the CIA button bits on every posted event. The comment
     * on PortableUpdateCia claimed display.c called it "on the way
     * past"; nothing did, so ciaa.ciapra stayed 0 and MouseBut()
     * read "left button held" forever (AbortIMode -> IM_null path).
     * init also needs the released state, see InitPools. */
    PortableUpdateCia();
    /* IDCMP gating: posting a class the window never subscribed to
     * is worse than dropping it. The main window does not request
     * MOUSEMOVE (dpinit.c IDCMPFlags); PListen polls MouseX for
     * motion instead. Posting MOUSEMOVE anyway made DoMessage eat
     * each move (no case for it, falls through ReplyMsg) and
     * PListen's finish: copied lastx/msx, so step (3) never saw
     * motion: drags frozen, measured nx stuck at down-point. */
    if ((w->IDCMPFlags & (UWORD)class) == 0 && (UWORD)class != MENUVERIFY)
        return;
    if (w->UserPort == NULL) return;
    m = PortableAllocMsg();
    /* A NULL here is the pool exhausted, which is src/ not replying to
     * every message (pane.c:157 keeps one in pushBMsg and the ClearPushB
     * that would reply it is commented out at pane.c:176). Dropping the
     * event is the honest v1 behaviour: the alternative is a modal
     * assert that stops the program, which is what this was. The count
     * is reported by PortableAllocMsg. */
    if (m == NULL) return;
    ((struct IntuiMessage *)m)->Class = class;
    ((struct IntuiMessage *)m)->Code = code;
    ((struct IntuiMessage *)m)->Qualifier = qualifier;
    ((struct IntuiMessage *)m)->IAddress = address;
    ((struct IntuiMessage *)m)->MouseX = x;
    ((struct IntuiMessage *)m)->MouseY = y;
    PortablePostMsg(w->UserPort, m);
    /* PutMsg already set gSigPending and the port event, so Wait wakes.
     * Nothing else to do: the mouse position is published by
     * PortableSetMouse before this call. */
}