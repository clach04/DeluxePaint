/* Built-in PNG codec seam (hash:6725b3cc). Called from src/dpio.c
 * under #ifdef PORTABLE_HOST only; the Amiga build never links this
 * file. No Win32 types in this header: hostcheck force-includes
 * amiga-stubs.h without windows.h. */
#ifndef PORTABLE_PNG_H
#define PORTABLE_PNG_H

#include <exec/types.h>

/* Load an indexed PNG (colour type 3) into Amiga planes + RGB12
 * palette. bm must already be sized (hidbm: exact screen size, like
 * IFF's ResizePic contract). Returns TRUE on success. On failure
 * returns FALSE and leaves *badFit set when the picture dimensions
 * do not match the bitmap (caller maps that to its BAD_FIT message).
 * colors[] is WORD[32] RGB12 (0x0RGB nibbles), as GetColors yields.
 * Only the first nColors palette entries are replaced. */
BOOL PortablePngLoad(const char *name, struct BitMap *bm,
                     WORD *colors, int nColors, BOOL *badFit);

/* Write bm as indexed 8bpp PNG (colour type 3 + PLTE) with the
 * RGB12 palette expanded to RGB888, zlib stream of stored DEFLATE
 * blocks (valid PNG, uncompressed). Returns TRUE on success. */
BOOL PortablePngSave(const char *name, struct BitMap *bm,
                     const WORD *colors, int nColors);

/* TRUE when name ends in .png (case-insensitive). */
BOOL PortablePngName(const char *name);

#endif
