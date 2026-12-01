/* Portable layer: does the message pool recycle?
 *
 * src/ does not reply to every message it takes -- CheckForKey
 * (src/pane.c:159) parks one in pushBMsg and only getch replies it, and
 * WaitRefrMessage (pane.c:216) hands one to a caller that may never look
 * at it -- so the pool has to bound how long a message can be held, or
 * input stops working after a couple of dozen events.
 *
 * This drives the pool through its two portable entry points, with no
 * window and no src/, and checks the properties that matter:
 *
 *   1. a replied message is reused, so a long run does not exhaust;
 *   2. a message that is never replied does not drain the pool.
 *
 * Not part of dpaint.exe; built and run on its own. */
#include <stdio.h>
#include <string.h>
#include <exec/types.h>
#include "portable/input.h"
#include "portable/display.h"

/* The pool is MAX_MSGS in input.c and is not exported. Take until the
 * pool refuses rather than assuming the number: the property under test
 * is that it refuses at a bounded count, not that the count is 64. */
#define CAP 256

static int fails = 0;

static void ck(int ok, const char *what) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

int main(void) {
    struct Message *held[CAP];
    int i, n = 0;

    /* 1. Take messages without replying. The pool must refuse at a
     *    bounded count -- this is the leak src/ spring. */
    while (n < CAP) {
        held[n] = PortableAllocMsg();
        if (held[n] == NULL) break;
        n++;
    }
    printf("     pool refused after %d unreplied messages\n", n);
    ck(n > 0 && n < CAP, "pool is bounded, not unbounded");

    /* 2. Reply them all. Every message must come back: allocating the
     *    same number again must succeed. */
    for (i = 0; i < n; i++) ReplyMsg(held[i]);
    for (i = 0; i < n; i++) {
        held[i] = PortableAllocMsg();
        if (held[i] == NULL) break;
    }
    printf("     after replying all, reallocated %d of %d\n", i, n);
    ck(i == n, "a replied message is reused");
    for (i = 0; i < n; i++) ReplyMsg(held[i]);

    /* 3. The pattern src/ actually produces: one message held while the
     *    next is taken, repeatedly. This is CheckForKey's pushBMsg. */
    {
        struct Message *parked = NULL;
        int ok = 1;
        for (i = 0; i < 4 * n; i++) {
            struct Message *m = PortableAllocMsg();
            if (m == NULL) { ok = 0; break; }
            /* src/ takes a new one before it replies the held one. */
            if (parked != NULL) ReplyMsg(parked);
            parked = m;
        }
        if (parked != NULL) ReplyMsg(parked);
        ck(ok, "one held message never exhausts the pool");
    }

    printf("%s\n", fails ? "FAILURES" : "ALL OK");
    return fails ? 1 : 0;
}
