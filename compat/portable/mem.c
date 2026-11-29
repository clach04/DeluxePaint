/* Portable layer, seam S1: exec/memory.h.
 * Host implementation. No Amiga dependency. */
#include "portable/mem.h"
#include <stdlib.h>
#include <string.h>

void *AllocMem(ULONG size, ULONG flags) {
    /* size 0 is legal on the Amiga and returns a non-NULL pointer. */
    if (size == 0) size = 1;
    void *p = malloc((size_t)size);
    if (p == NULL) return NULL;
    if (flags & MEMF_CLEAR) memset(p, 0, (size_t)size);
    return p;
    }

void FreeMem(void *ptr, ULONG size) {
    (void)size;   /* the Amiga needs the size; malloc does not */
    free(ptr);
    }

ULONG AvailMem(ULONG flags) {
    /* No portable equivalent. Report a large constant so the callers
     * that size a bitmap from it do not fail on a host. */
    (void)flags;
    return 0x7fffffffUL;
    }

void CopyMem(const void *src, void *dst, ULONG size) {
    memmove(dst, src, (size_t)size);
    }