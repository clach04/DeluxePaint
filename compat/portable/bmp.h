/* Built-in BMP codec seam (hash:68a4a54d follow-up, hash:aae6bfe8).
 * Called from src/dpio.c under #ifdef PORTABLE_HOST only; the Amiga
 * build never links this file. No Win32 types in this header:
 * hostcheck force-includes amiga-stubs.h without windows.h. */
#ifndef PORTABLE_BMP_H
#define PORTABLE_BMP_H

#include <exec/types.h>

/* Load an uncompressed BMP into Amiga planes + RGB12 palette.
 * bm must already be sized (hidbm: exact screen size, like IFF's
 * ResizePic contract). Returns TRUE on success. On failure returns
 * FALSE and leaves *badFit set when the picture dimensions do not
 * match the bitmap (caller maps that to its BAD_FIT message).
 * colors[] is WORD[32] RGB12 (0x0RGB nibbles), as GetColors yields. */
BOOL PortableBmpLoad(const char *name, struct BitMap *bm,
                     WORD *colors, int nColors, BOOL *badFit);

/* Write bm as 8bpp indexed BMP with the RGB12 palette expanded to
 * RGB888. Uncompressed BI_RGB (the BMP norm; "lack of compression
 * OK" per user). Returns TRUE on success. */
BOOL PortableBmpSave(const char *name, struct BitMap *bm,
                     const WORD *colors, int nColors);

/* TRUE when name ends in .bmp (case-insensitive). */
BOOL PortableBmpName(const char *name);

#endif
