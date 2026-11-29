# Fake headers and the compile-driven loop

How `compat/fakeos/` works, and how to grow a port by reading compiler
errors instead of guessing. Companion to `docs/audit/PLAN.md`: PLAN.md
says what to build, this says how to grow the headers that let `src/`
compile unchanged.

## The idea

`src/` is 78 K&R C files that include the Amiga NDK. The NDK is not on
this host and may never be. So the headers are replaced with fakes, and
the fakes are grown one compiler error at a time until `src/` compiles.
The compiler is the specification: it tells you which field is missing,
which constant is undefined, which struct is incomplete. You never
guess an API from documentation, you read it off the call sites.

This is not a mock. The fakes declare the same names with the same
shapes `src/` already uses. When the port is done, the fakes are the
portable API.

## Layout

    compat/fakeos/
      exec/types.h        typedefs only (UBYTE, WORD, LONG, SHORT, ...)
      amiga-stubs.h       constants, structs, prototypes. Force-included.
      host-decls.h        symbols src/ never declares (mDispOB, obmv, exit)
      printf-stub.h       printf prototype, excluded for lattice.c only
      __chip.h            #define __chip
      exec/*.h graphics/*.h intuition/*.h hardware/*.h
      libraries/*.h devices/*.h workbench/*.h clib/*.h
                          empty; they exist to satisfy #include

Only four files carry content. The other 36 are empty on purpose: an
empty header satisfies the preprocessor, and all the real declarations
live in `amiga-stubs.h`, which the check force-includes. That keeps the
declarations in one place while `src/` keeps its original `#include`
lines.

`amiga-stubs.h` is included with `-include`, so it is present in every
translation unit before `src/`'s own headers. That is what lets a
single file declare `struct BitMap` for all 78 files.

## The loop

    export PATH="/c/compilers/strawberry-perl-5.38.2.2-64bit-portable/c/bin:$PATH"
    ./tools/hostcheck.sh

The script compiles every file with `-fsyntax-only` and prints one
`FAIL <file> (<n>)` block per file with errors. Take the first error,
fix the header, re-run. Repeat.

### Reading an error

    src/bitmaps.c:45:11: error: 'PLANEPTR' undeclared

A missing typedef. Add it to `exec/types.h` (if it is a base type) or
`amiga-stubs.h` (if it is Amiga-specific). Look at the use:

    bm->Planes[i] = (PLANEPTR)ChipAlloc(psize);

So `PLANEPTR` is whatever `ChipAlloc` returns assigned to `Planes[]`.
`Planes` is `PLANEPTR *`, `ChipAlloc` returns `UBYTE *`, so
`typedef UBYTE *PLANEPTR;`.

    src/prism.h:104:30: error: invalid use of undefined type 'struct BitMap'

An incomplete struct. Add the fields the file actually touches, in the
order the initializers demand. Find them with:

    grep -rho '->[A-Za-z_][A-Za-z0-9_]*' src/*.c | sort -u

For `BitMap` that is `Planes Rows BytesPerRow Depth`. Field ORDER comes
from positional initializers, not from the NDK:

    grep -rn "struct BitMap .*= *{" src/*.c

### The four error classes you will meet

| Error | Means | Fix |
|---|---|---|
| `'X' undeclared` | missing constant or typedef | add `#define` / `typedef` |
| `undefined type 'struct X'` | struct not declared | add the struct with the fields used |
| `has no member named 'y'` | field missing or misnamed | add the field, check the access site |
| `initializer element is not computable at load time` | a static initializer uses a non-constant | field ORDER is wrong, or the source is genuinely broken |

The fourth is the one that teaches you the field order. Example:

    local struct IntuiText itOp = ITInit("Load...");

expands to 8 elements. The 7th is the text pointer (from
`symreq.c:49`, which passes a `struct IntuiText *` as the 7th), the 6th
is the font. That fixes the layout:

    struct IntuiText {
        UBYTE FrontPen, BackPen;
        UBYTE DrawMode;
        WORD  LeftEdge, TopEdge, Width;
        void *ITextFont;
        char *IText;
        struct IntuiText *NextText;
    };

Get the order wrong and you get a cascade of "not computable" errors
across every file that initializes one. That cascade is the signal to
stop patching fields and re-derive the order.

### Preprocessing to see the truth

When an error makes no sense, look at what the compiler actually sees:

    gcc -E -Isrc -Icompat -Icompat/fakeos -DDOWB \
      -include compat/fakeos/amiga-stubs.h \
      -include compat/fakeos/__chip.h src/symreq.c > /tmp/exp.c

Then find the initializer in `/tmp/exp.c`. This is how the `IntuiText`
and `Gadget` layouts were recovered.

## Rules

1. **Add only what the compiler asks for.** No speculative fields, no
   "the real NDK probably has this".
2. **Shape from the call site, not from a spec.** The field list is
   whatever `->field` appears in `src/`. The order is whatever the
   initializers demand.
3. **Never edit `src/` to make an error go away.** If the source is
   genuinely broken, record it and leave it. Two are known (see PLAN.md).
4. **One error at a time, re-run after each.** Batch fixes hide which
   change caused which result.
5. **When the same error appears in many files, fix the header, not the
   files.** A per-file workaround is a sign the struct is wrong.
6. **Keep the file ASCII.**
7. **Commit nothing** unless asked.

## Current state

76 of 78 files parse clean. Two failures, both real source defects, both
deliberately unfixed:

| File | Error |
|---|---|
| `src/packerf.c:47` | `PackRow` declared `int()`, defined `LONG` |
| `src/palette.c:287` | `&_TestFont` in a static initializer |

The check exits 1 because of them. That is the expected result, not a
regression. `tools/hostcheck.sh` prints `hostcheck: 2 file(s) with
errors` when the tree is healthy.

## Using this in a new session

### The prompt

    Read docs/audit/PLAN.md and follow it as directives, then CONTEXT.md.
    Read docs/audit/FAKE-HEADERS.md before touching compat/fakeos/.

    Hard rules:
    - Never edit src/. If a step seems to need it, stop and ask.
    - ASCII only in files you write.
    - Never git commit, git push, git add -A, or git add .; list files.
    - Every shell starts with:
      export PATH="/c/compilers/strawberry-perl-5.38.2.2-64bit-portable/c/bin:$PATH"
    - Use gmake, not make.
    - Verify with the commands given and paste the output.
    - One step at a time; stop after each for review.

    Start at step 1 (Baseline).

### Why the rules are phrased that way

- **PATH first** because gcc is not on the default PATH; every new shell
  in this environment starts without it.
- **gmake, not make** because GNU Make 4.4.1 is installed as `gmake`;
  plain `make` does not exist and the agent will otherwise conclude the
  Makefile is broken.
- **Never edit src/** because the whole design depends on `src/` being
  untouched; one "harmless" fix there invalidates the approach.
- **Stop after each step** because the steps are ordered by dependency
  and a fresh session that runs ahead will implement S4 before S3's
  struct shapes are settled, then have to redo it.
- **Paste the output** because "it compiles" is not verifiable; the
  script's `2 file(s) with errors` line is the health signal.

### What to watch for

- The agent may try to `mkdir` a real NDK tree. Redirect it to
  `compat/fakeos/`.
- The agent may report the 2 failures as regressions. They are not;
  PLAN.md lists them as known.
- The agent may add speculative struct fields "for completeness". Rule 1
  forbids it; the field list is the call sites, nothing more.
- If the agent edits `src/` and then says the error count dropped,
  revert. `git status --short src/` must be empty.

### When a real NDK appears

Point the check at it and delete the fakes:

    HOSTINCLUDE=/path/to/NDK_3.2/Include_H ./tools/hostcheck.sh

Expect the 2 defects to remain, plus the ones the fakes currently
absorb: `IntuitionBase` as `long` passed to `CloseLibrary`,
empty-parameter redeclarations at `dpinit.c:28-30`, duplicate `Custom`
extern at `mousebut.c:11`, 48 `__chip` sites. All listed in PLAN.md.