#ifndef PORTABLE_EXEC_H
#define PORTABLE_EXEC_H
/* Portable layer, seam S6: exec/memory.h, exec/devices.h,
 * exec/libraries.h and the timer device.
 *
 * Implemented in portable/exec.c. Amiga names and Amiga shapes: a device
 * is opened by name with a unit, an I/O request is a Message with a
 * command, and a library is a name in a table.
 *
 * This header must stay free of Win32 types: hostcheck force-includes
 * amiga-stubs.h into every src/ file without windows.h. The host state
 * hangs off incomplete pointers and plain LONGs, never off a HANDLE or
 * a DWORD. portable/exec.c includes portable/osapi.h first and casts.
 *
 * Allocation is NOT declared here. AllocMem, FreeMem, AvailMem and
 * CopyMem are seam S1 and live in portable/mem.h, which this header
 * includes. portable/mem.c is the single definition; redeclaring them
 * here would be two prototypes for one function, which is how step 6's
 * duplicate structs started. */
#include <exec/types.h>
#include "portable/mem.h"

/* ---- exec/devices.h ----
 * Only the timer device is implemented in v1. The printer device is a
 * confirmed v1 cut (see PLAN.md "v1 cuts"): src/print.c calls
 * OpenDevice("printer.device", ...) and DoIO, and both return failure
 * here rather than crashing. src/print.c is still compiled and linked,
 * it just never gets a printer. */
#define DEV_TIMER  1
#define DEV_PRINTER 2
#define DEV_OTHER  0

/* OpenDevice result codes. src/ compares the return against 0 and
 * nothing else (src/timer.c:27, src/print.c:31). */
#define DEV_OPEN_OK      0
#define DEV_OPEN_NOMEM   1
#define DEV_OPEN_UNKNOWN 2

/* ---- exec/libraries.h ----
 * OpenLibrary returns a LONG, not a pointer, because that is what src/
 * stores it in: `long GfxBase` (src/dpinit.c:24) and
 * `LONG DiskfontBase` (src/prism.c:149). The NDK returns a struct
 * Library pointer; src/ never dereferences one, it only passes the value
 * back to CloseLibrary, so the host keeps a table and hands out a small
 * integer. A pointer would still fit in a LONG on this host, but the
 * integer is what src/ was written against and what it compares to NULL. */
LONG  OpenLibrary(const char *name, LONG version);
void  CloseLibrary(LONG libBase);

/* ---- devices/timer.h ----
 * The request is a struct timerequest, declared in amiga-stubs.h. The
 * host needs no per-request allocation: the request is the caller's, as
 * on the Amiga, and the host remembers only which port to signal. */
LONG  OpenDevice(const char *name, LONG unit, void *ioRequest, LONG flags);
LONG  CloseDevice(void *ioRequest);
LONG  DoIO(void *ioRequest);
void  SendIO(void *ioRequest);

/* ---- exec/interserver.h ----
 * v1 cut: palette cycling is absent, so the interrupt server is not
 * installed. AddIntServer returns FALSE and RemIntServer is a no-op.
 * src/ccycle.c:120 is the only caller and it is inside the cut. */
BOOL  AddIntServer(LONG vector, void *interrupt);
void  RemIntServer(LONG vector, void *interrupt);

/* Portable only. Not Amiga names; src/ never calls these.
 * PortableTimerTick is what the window procedure calls on WM_TIMER, and
 * what a test calls to simulate one. It arms the request's port, which
 * is the whole mechanism: src/ waits on the port's signal bit. */
void  PortableTimerTick(void);
/* PortableTimerPending reports whether any request is armed. */
BOOL  PortableTimerPending(void);

#endif