# Host syntax check with stub Amiga headers

Purpose: run gcc over the unmodified `src/` tree without an NDK.

    ./tools/hostcheck.sh          # or: gmake hostcheck

Override the compiler or the header dir:

    HOSTCC=clang HOSTINCLUDE=/path/to/NDK_3.2/Include_H ./tools/hostcheck.sh

This is a syntax and type check only. It catches typos, missing
declarations, wrong argument counts, and type mismatches. It does not
prove the program runs, and it does not replace the vbcc `+kick13`
build.

## Layout

    compat/fakeos/
      exec/types.h          typedefs: BYTE WORD LONG SHORT UBYTE ...
      amiga-stubs.h         constants, structs, prototypes (force-included)
      host-decls.h          symbols the sources never declare
      printf-stub.h         printf prototype, for files without stdio.h
      __chip.h              #define __chip
      exec/*.h graphics/*.h intuition/*.h hardware/*.h
      libraries/*.h devices/*.h workbench/*.h clib/*.h
                            empty, exist to satisfy #include

`amiga-stubs.h` is force-included, so the per-header files stay empty
while the real declarations live in one place.

## Result

76 of 78 files parse clean. Two known source defects remain, both
reported by the script and both real:

| File | Error | Cause |
|---|---|---|
| `src/packerf.c:47` | conflicting types for `PackRow` | `compat/iff/packer.h:30` declares it `int()`, the definition is `LONG` |
| `src/palette.c:287` | initializer element is not computable at load time | `&_TestFont` in a static initializer; C forbids, Lattice allowed |

Neither is a stub artifact. Both are listed in
`docs/audit/portable-v1-plan.md` under "Known source defects".

## Populating the stubs

Rule: add a declaration only when the script reports it missing, and
copy the shape from the calling code, not from a spec. Struct field
ORDER is the part that matters, because the sources use positional
initializers. Current layouts were derived from:

    menu.c:40        ITInit  -> IntuiText, 8 fields
    symreq.c:49      titleText -> IntuiText text pointer is 7th
    fnreq.c:128      cancelgadget -> Gadget, 14 fields
    symreq.c:91      cyclicGadget -> Gadget field order
    fnreq.c:202      filestr -> StringInfo, 15 fields
    palette.c:300    InitSliderImage -> Image, ImageData is a pointer
    fnreq.c:96       reqborder -> Border, XY is a plain pointer
    fontinit.c:42    AvailFonts -> af_Type + af_Attr
    timer.c:25       timerequest -> tr_node.io_Message is a struct

Constants in demand: `NULL JAM1 JAM2 MEMF_* RAWKEY MOUSEBUTTONS
GADGETUP GADGETDOWN MOUSEMOVE GADGIMMEDIATE RELVERIFY GADGIMAGE
GADGHCOMP ENDGADGET CHECKIT BOOLGADGET STRGADGET REQGADGET SELECTDOWN
SELECTUP MENUUP MENUDOWN MENUNULL MENUENABLED CHECKED ITEMTEXT
ITEMENABLED HIGHCOMP GADGHBOX FREEHORIZ FREEVERT AUTOKNOB AREAOUTLINE
BORDERLESS GRELRIGHT GRELBOTTOM RMBTRAP REFRESHWINDOW HIRES LACE
CUSTOMSCREEN WBENCHSCREEN SHARED_LOCK ACCESS_WRITE MODE_OLDFILE
MODE_NEWFILE OFFSET_* PLANEPTR FPF_ROMFONT FPF_DISKFONT AFF_MEMORY
AFF_DISK LONGINT PROPGADGET PRD_DUMPRPORT NT_MSGPORT NT_INTERRUPT
TOPAZ_SIXTY ERROR_OBJECT_NOT_FOUND COMMWIDTH CHECKWIDTH`.

`MAXBODY` is used at `src/palette.c:149-152` but defined nowhere in the
tree or in any Amiga header. `palette.c:890` says 16 bits yields
0..0xFFFF, so the stub uses `0xffff`. Class D gap, not a stub.

## When a real NDK appears

Point `HOSTINCLUDE` at it and delete `compat/fakeos/`. Expect the two
defects above to remain, plus these, which the stubs currently absorb:

- `IntuitionBase` declared `long`, passed to `CloseLibrary`
  (`src/dpinit.c:98,315,341`).
- empty-parameter redeclarations of `OpenWindow` `Intuition`
  `OpenScreen` at `src/dpinit.c:28-30`.
- duplicate `extern volatile struct Custom custom;`
  (`src/mousebut.c:11`).
- 48 `__chip` annotations in 9 files, all handled by `__chip.h`.