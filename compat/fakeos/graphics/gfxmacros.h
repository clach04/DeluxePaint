/* Host-side stand-in for Amiga graphics/gfxmacros.h.
 *
 * Empty, as on the Amiga: the NDK's gfxmacros.h is all macros and src/
 * uses none of them. Kept empty deliberately -- see the note at the
 * bottom. */
#ifndef PORTABLE_GFXMACROS_H
#define PORTABLE_GFXMACROS_H

/* Nothing here. A declaration in this file is visible to every src/ file
 * (system.h includes it), which makes it the one host-side place a
 * cross-file prototype could go without editing src/. It is empty
 * because no spelling works:
 *
 *   - `Box *f(Box*)` -- Box is not declared yet. This file is included
 *     from src/system.h, before src/prism.h, so the typedef is unknown.
 *   - `struct Box *f(struct Box*)` -- the Box typedef at src/prism.h:123
 *     is an UNNAMED struct, so `struct Box` is a different type.
 *   - `void *f(void*)` -- conflicts with the definition's return type.
 *   - `typedef struct Box Box;` plus `Box *f(Box*)` -- conflicts with
 *     prism.h's own typedef of an anonymous struct.
 *
 * The defect is real and is recorded in docs/audit/PLAN.md: MakeBox,
 * BoxTwoPts and BoxThreePts (src/box.c) and UpdtSibs (src/magwin.c) take
 * or return Box* with no prototype in scope, so a caller assumes int and
 * truncates the pointer to 32 bits. Measured on the first mouse move:
 * `mov %eax,%ecx` after `call BoxTwoPts`, then a fault in UpdtSibs on
 * 0x130e6e50 for a Box at 0x7ff7130e6e50. Invisible on a 32-bit m68k,
 * fatal on the host.
 *
 * The fix belongs in src/prism.h, next to the Box typedef, under
 * PORTABLE_HOST. That is the only place the type is in scope for every
 * caller. It needs the same approval as the other src/ guards. */

#endif