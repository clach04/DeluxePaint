#ifndef OSAPI_H
#define OSAPI_H
/* Portable layer: the one place the Win32 function names are bent to
 * fit. Included FIRST in every portable .c file, before windows.h and
 * before any portable header.
 *
 * windows.h exports eight names that src/ also calls with Amiga
 * meanings. Renaming the Win32 side here leaves the Amiga names free
 * for portable/display.h, portable/dos.h and the rest, which are read
 * afterwards. WIN32_LEAN_AND_MEAN drops the Win32 declarations that
 * collide with Amiga calls outright (CloseWindow, MoveWindow,
 * SizeWindow, Draw, Text, Open, Read, Write, Close); the renames below
 * cover the ones a future seam may still need from windows.h. NOUSER
 * stays undefined: user32 is used.
 *
 * BYTE and WORD are deliberately NOT renamed. windows.h typedefs them
 * unsigned, exec/types.h typedefs them signed, and a macro rename only
 * moves the clash onto UBYTE and UWORD. The two lines that settle it
 * are the guard in compat/fakeos/exec/types.h. Keeping the Amiga
 * signedness is the point: WORD is a signed coordinate in src/, and
 * hostcheck would not see a portable build where it is not.
 *
 * Never pass -D for any of these on the command line: that would rename
 * symbols inside src/ too. No portable header includes windows.h. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#define CloseWindow AmigaCloseWindow
#define MoveWindow  AmigaMoveWindow
#define SizeWindow  AmigaSizeWindow
#define Draw        AmigaDraw
#define Text        AmigaText
#define Open        AmigaOpen
#define Read        AmigaRead
#define Write       AmigaWrite
#define Close       AmigaClose

#endif