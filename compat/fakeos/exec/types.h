#ifndef EXEC_TYPES_H
#define EXEC_TYPES_H
/* Minimal host-side stand-in for the Amiga NDK exec/types.h.
 * Only what the DeluxePaint sources reference. Not ABI-accurate:
 * LONG is 32-bit here, 32-bit on m68k too, so this is close enough
 * for a syntax check. Do not use for code generation. */

typedef unsigned char  UBYTE;
typedef unsigned short UWORD;
typedef unsigned long  ULONG;
/* The portable build reads windows.h first (compat/portable/osapi.h),
 * which typedefs BYTE and WORD unsigned. Repeating them here with the
 * opposite signedness is an error, so the portable build skips them.
 * The host syntax check never defines OSAPI_H, so src/ keeps the signed
 * Amiga spelling. See compat/portable/README.md. */
#ifndef OSAPI_H
typedef signed char    BYTE;
typedef signed short   WORD;
#endif
typedef signed long    LONG;
typedef unsigned short USHORT;
typedef signed short   SHORT;   /* Lattice-ism used by prism.h */
typedef void          *APTR;
typedef LONG           BPTR;
typedef LONG           IPTR;
#ifndef OSAPI_H
typedef short          BOOL;    /* Amiga BOOL is short-sized; host int
                                   spanned ShiftKey+AltKey (site 3).
                                   Portable builds keep Win32 int BOOL
                                   via windows.h (OSAPI_H guard). */
#endif

#ifndef TRUE
#define TRUE  1
#define FALSE 0
#endif

#endif