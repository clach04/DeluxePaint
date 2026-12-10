#ifndef PORTABLE_INPUT_H
#define PORTABLE_INPUT_H
/* Portable layer, seam S4: exec/ports.h, exec/tasks.h and the raw CIA
 * replacement in hardware/cia.h.
 *
 * Amiga names and Amiga struct shapes. The structs Message, MsgPort,
 * Node, List, Process and IntuiMessage are declared in
 * compat/fakeos/amiga-stubs.h, which includes this header after step
 * 6a; they are NOT repeated here.
 *
 * This header must stay free of Win32 types: hostcheck force-includes
 * amiga-stubs.h into every src/ file without windows.h.
 *
 * Host state hangs off incomplete pointers, never off extra Amiga
 * fields, because src/ touches the Amiga layout directly. */
#include <exec/types.h>

struct Window;

/* ---- exec/ports.h ---- */
#define PA_SIGNALED 0
#define PA_IGNORE   1
#define PA_SOFTINT  2
#define PA_NODATA   3

/* ---- exec/tasks.h ---- */
/* NT_TASK and NT_MSGPORT come from amiga-stubs.h; only the signal
 * constants are new here. */
#define SIGB_ABORT   0
#define SIGF_ABORT   (1UL << SIGB_ABORT)

struct MsgPort *CreatePort(const char *name, long pri);
void  DeletePort(struct MsgPort *port);
struct MsgPort *FindPort(const char *name);
void  AddPort(struct MsgPort *port);
void  RemPort(struct MsgPort *port);

/* ---- exec/messages.h ---- */
struct Message *GetMsg(struct MsgPort *port);
void  PutMsg(struct MsgPort *port, struct Message *msg);
void  ReplyMsg(struct Message *msg);

/* ---- exec/tasks.h ---- */
ULONG Wait(ULONG signals);
void  Forbid(void);
void  Permit(void);
struct Process *FindTask(const char *name);

/* ---- hardware/cia.h: the two buttons, as bits 1 and 2 ---- */
SHORT MouseBut(void);

/* Portable only. Not Amiga names; src/ never calls these. The window
 * procedure in display.c feeds them. */
struct Message *PortableAllocMsg(void);
void  PortablePostMsg(struct MsgPort *port, struct Message *msg);
void  PortableSetMouse(struct Window *w, WORD x, WORD y);
void  PortableSignal(ULONG sigBits);
BOOL  PortableForbidding(void);
void  PortablePostEvent(struct Window *w, UWORD class, UWORD code,
                        UWORD qualifier, void *address, WORD x, WORD y);
void  PortableUpdateCia(void);
BOOL  PortablePumpWait(unsigned long ms);

#endif