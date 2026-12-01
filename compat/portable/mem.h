#ifndef PORTABLE_MEM_H
#define PORTABLE_MEM_H
/* Portable layer, seam S1: exec/memory.h.
 * Implemented in portable/mem.c. Amiga names, portable behaviour.
 * MEMF_CHIP is accepted and ignored: on the Amiga it meant chip RAM,
 * on a host every allocation is equally fast. MEMF_CLEAR is honoured. */
#include <exec/types.h>

#define MEMF_PUBLIC 0x0001
#define MEMF_CHIP   0x0002
#define MEMF_CLEAR  0x0004
#define MEMF_ANY    0x0000

void *AllocMem(ULONG size, ULONG flags);
void  FreeMem(void *ptr, ULONG size);
ULONG AvailMem(ULONG flags);
void  CopyMem(const void *src, void *dst, ULONG size);

/* DAlloc (src/dalloc.c:18) and ChipAlloc (:27) allocate a block with the
 * size stored in its first four bytes, and no header declares them, so
 * every caller assumes int and the returned pointer is truncated to 32
 * bits: `cltq` after `call DAlloc`, then a fault on the store through
 * the truncated pointer. Measured on the host, not inferred. A 32-bit
 * m68k pointer survives the truncation, which is why the drop never saw
 * it. The definitions in src/dalloc.c are K&R and stay that way. */
UBYTE *DAlloc(LONG size, USHORT flags);
UBYTE *ChipAlloc(LONG size);
void  DFree(UBYTE *p);

#endif