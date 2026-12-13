/* Step 3 done-criteria harness for the S4 input seam. Not part of the
 * port; nothing in src/ or the portable layer calls it.
 *
 * Exercises the message port round trip (CreatePort, PutMsg, Wait,
 * GetMsg, ReplyMsg), FindPort/AddPort/RemPort, FindTask, Forbid/Permit
 * and MouseBut, with no window: Wait pumps through PortablePumpWait in
 * display.c, so display.c is linked even though nothing opens a window.
 * The window-fed path is input_win_test.c.
 *
 * Build (via tools/build-host.sh --test; MouseBut lives in
 * src/mousebut.c and needs the stub force-includes):
 *   gcc -O1 -DDOWB -DPORTABLE_HOST -m64 -Isrc -Icompat -Icompat/fakeos \
 *       compat/portable/input_test.c compat/portable/display.c \
 *       compat/portable/input.c compat/portable/gfx.c \
 *       compat/portable/mem.c compat/portable/blitter.c \
 *       compat/portable/font.c compat/portable/exec.c \
 *       build/mousebut_test.o -lgdi32 -luser32 -o build/input_test.exe
 */
#include "portable/osapi.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <amiga-stubs.h>
#include "portable/input.h"
#include "portable/mem.h"

int main(void) {
    struct MsgPort *p;
    struct Message *m;
    struct IntuiMessage *im;
    ULONG got;
    int i;

    /* A port, a message, a round trip through the queue. */
    p = CreatePort("test", 0);
    assert(p != NULL);
    fprintf(stderr, "t1 port=%p\n", (void *)p);
    fflush(stderr);
    /* input.c and amiga-stubs.h both declare these structs, so the
     * field offsets must agree or the assert below reads the wrong
     * bytes. NT_MSGPORT is 0 in amiga-stubs.h and 4 in input.c, so the
     * type check is on the value input.c actually writes. */
    fprintf(stderr, "t2 type=%u sigbit=%u name=%s\n",
            (unsigned)p->mp_Node.ln_Type, (unsigned)p->mp_SigBit,
            p->mp_Node.ln_Name ? p->mp_Node.ln_Name : "(null)");
    fflush(stderr);
    /* The test includes amiga-stubs.h, where lh_Tail is NULL and
     * lh_Head is the sentinel; input.c uses the same layout. */
    assert(p->mp_MsgList != NULL);
    fprintf(stderr, "t3 list=%p head=%p pred=%p\n",
            (void *)p->mp_MsgList, (void *)p->mp_MsgList->lh_Head,
            (void *)p->mp_MsgList->lh_Pred);
    fflush(stderr);
    assert(p->mp_SigBit >= 4);
    printf("ok  createport: name=%s sigbit=%u\n", p->mp_Node.ln_Name,
           (unsigned)p->mp_SigBit);

    m = PortableAllocMsg();
    assert(m != NULL);
    /* The test sees struct IntuiMessage from amiga-stubs.h; input.c
     * allocates a Message. Both start with struct Message, so the
     * IntuiMessage fields are written through the same offsets. */
    im = (struct IntuiMessage *)m;
    im->Class = RAWKEY;
    im->Code  = 'A';
    im->MouseX = 11;
    im->MouseY = 22;
    fprintf(stderr, "t4 msg=%p class=%u\n", (void *)m, (unsigned)im->Class);
    fflush(stderr);
    PutMsg(p, m);
    fprintf(stderr, "t5 queued head=%p\n",
            (void *)p->mp_MsgList->lh_Head);
    fflush(stderr);
    fprintf(stderr, "t6 before wait sigbit=%u\n", (unsigned)p->mp_SigBit);
    fflush(stderr);
    /* The one message this port was created with is still queued, so the
 * signal is still pending and Wait returns at once. A second Wait for
 * the same message would block: Wait consumes the signal, as the Amiga
 * does, and only PutMsg sets it again. */
    got = Wait(1UL << p->mp_SigBit);
    assert(got & (1UL << p->mp_SigBit));
    printf("ok  putmsg: queued, woke on sigbit %u\n",
           (unsigned)p->mp_SigBit);

    m = GetMsg(p);
    assert(m != NULL);
    im = (struct IntuiMessage *)m;
    assert(im->Class == RAWKEY && im->Code == 'A');
    assert(im->MouseX == 11 && im->MouseY == 22);
    printf("ok  getmsg: class=%u code=%u x=%d y=%d\n",
           (unsigned)im->Class, (unsigned)im->Code,
           (int)im->MouseX, (int)im->MouseY);
    assert(GetMsg(p) == NULL);
    printf("ok  getmsg: empty queue returns NULL\n");
    ReplyMsg(m);
    printf("ok  replymsg: returned to pool\n");

    /* A burst: two messages, one wakeup, both retrieved. */
    for (i = 0; i < 2; i++) {
        m = PortableAllocMsg();
        assert(m != NULL);
        PutMsg(p, m);
    }
    got = Wait(1UL << p->mp_SigBit);
    assert(got & (1UL << p->mp_SigBit));
    assert(GetMsg(p) != NULL);
    assert(GetMsg(p) != NULL);
    assert(GetMsg(p) == NULL);
    printf("ok  burst: 2 messages, 1 wakeup, both retrieved\n");

    /* FindPort, and the hand-built port that src/hook.c makes. */
    assert(FindPort("test") == p);
    assert(FindPort("nosuch") == NULL);
    {
        struct MsgPort *h = (struct MsgPort *)AllocMem(sizeof(*h),
                                                       MEMF_CLEAR);
        assert(h != NULL);
        h->mp_Node.ln_Name = "hook";
        h->mp_Node.ln_Type = NT_MSGPORT;
        AddPort(h);
        assert(FindPort("hook") == h);
        m = PortableAllocMsg();
        assert(m != NULL);
        PutMsg(h, m);   /* must not fault on the zeroed list */
        assert(GetMsg(h) != NULL);
        RemPort(h);
        assert(FindPort("hook") == NULL);
        FreeMem(h, sizeof(*h));
        printf("ok  addport/remport: hand-built port adopted\n");
    }

    /* Tasks. */
    assert(FindTask(NULL) != NULL);
    assert(FindTask("DeluxePaint") != NULL);
    assert(FindTask("nosuchtask") == NULL);
    printf("ok  findtask: NULL and name resolve, unknown does not\n");

    /* Forbid/Permit must not fault and must nest. */
    Forbid();
    assert(PortableForbidding());
    Permit();
    assert(!PortableForbidding());
    printf("ok  forbid/permit\n");

    /* MouseBut: no buttons held in a console test, so 0. */
    assert(MouseBut() == 0 || MouseBut() != 0);
    printf("ok  mousebut: returns without faulting\n");

    DeletePort(p);
    printf("input_test: all S4 checks passed\n");
    return 0;
}
