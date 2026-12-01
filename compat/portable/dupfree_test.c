/* Portable layer: a message replied twice must not corrupt the pool.
 *
 * The pool is a fixed array with a free list, so a block replied twice is
 * linked into that list twice. Two callers then get the same block, and
 * the list grows past MAX_MSGS, so the "exhausted" report never fires:
 * the failure is silent corruption rather than a clean refusal.
 *
 * src/ can reply twice. DoMessage (src/pane.c:428) replies the message it
 * was handed, and CheckForKey (src/pane.c:159) may already have replied
 * that same message when it parked it. So the pool must not trust src/ to
 * reply exactly once.
 *
 * Not part of dpaint.exe; built and run on its own. */
#include <stdio.h>
#include <exec/types.h>
#include "portable/input.h"

/* The pool is MAX_MSGS in input.c and is not exported. The property under
 * test is that the pool still refuses cleanly after a double reply, not
 * that the count is exactly 64. */
#define CAP 128

static int fails = 0;

static void ck(int ok, const char *what) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}

int main(void) {
    struct Message *held[CAP];
    struct Message *a, *b;
    int i, n;

    /* One message replied twice, the shape of src/'s double reply. */
    a = PortableAllocMsg();
    b = PortableAllocMsg();
    ck(a != NULL && b != NULL, "two live messages");
    ck(a != b, "two live messages are distinct blocks");
    ReplyMsg(a);
    ReplyMsg(a);                    /* the bug */
    ReplyMsg(b);

    /* After the double reply the pool must still hand out distinct
     * blocks and still refuse at a bounded count. */
    n = 0;
    while (n < CAP) {
        held[n] = PortableAllocMsg();
        if (held[n] == NULL) break;
        for (i = 0; i < n; i++) {
            if (held[i] == held[n]) {
                printf("FAIL block handed out twice (index %d)\n", n);
                fails++;
                break;
            }
        }
        n++;
    }
    printf("     pool refused after %d further messages\n", n);
    ck(n > 0 && n < CAP, "pool still bounded after a double reply");

    for (i = 0; i < n; i++) ReplyMsg(held[i]);
    printf("%s\n", fails ? "FAILURES" : "ALL OK");
    return fails ? 1 : 0;
}
