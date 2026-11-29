#ifndef HOST_DECLS_H
#define HOST_DECLS_H
/* Declarations the sources rely on but never include. Each one is a real
 * gap in the drop, not a stub: the symbol exists in another .c file with
 * no prototype, or the call is K&R with no declaration at all.
 * Force-included by `make hostcheck`; the vbcc build must fix these in
 * the sources or add a shared header.
 * The CRT functions are declared here because no stdio.h/stdlib.h is
 * reachable from system.h and +kick13 has no libc. */
void exit();
void mDispOB();
void obmv();
/* stdio.h is only reachable from compat/lattice.c; declaring CRT
 * prototypes here would clash there. The other 77 files get implicit
 * declarations, which is the finding, not a stub bug.
 * printf is the exception: prism.h:358 turns dprintf into printf, so
 * every dprintf site is an implicit declaration, which is an error under
 * gcc 13 and a warning under vbcc. The prototype is NOT given here:
 * compat/lattice.c includes stdio.h, and a K&R declaration clashes
 * with it. That clash is itself the finding. */





int tolower();

#endif
