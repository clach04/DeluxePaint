/* prism.h:358 defines dprintf as `if (haveWBench) printf`, so every debug
 * call needs a printf prototype. It cannot live in amiga-stubs.h:
 * compat/lattice.c includes stdio.h and a second declaration is an error.
 * This header is force-included only for files that do NOT include
 * stdio.h, i.e. everything except compat/lattice.c. */
#ifndef PRINTF_STUB_H
#define PRINTF_STUB_H
int printf(const char *, ...);
#endif
