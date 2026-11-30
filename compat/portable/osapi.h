#ifndef OSAPI_H
#define OSAPI_H
/* Portable layer: the one place the Win32 function names are bent to
 * fit. Included FIRST in every portable .c file, before windows.h and
 * before any portable header.
 *
 * The renames exist because windows.h exports names that src/ also
 * calls with Amiga meanings. Which set applies depends on how much of
 * windows.h got in, and the two cases are not the same:
 *
 *  - WIN32_LEAN_AND_MEAN drops the declarations of CloseWindow,
 *    MoveWindow, SizeWindow, Draw, Text, Open, Read, Write and Close
 *    outright, so src/ can call all nine with Amiga meanings and the
 *    portable headers can declare them. hostcheck never includes
 *    windows.h at all, so it sees the Amiga names unrenamed.
 *  - DeleteFile is NOT dropped by WIN32_LEAN_AND_MEAN: fileapi.h
 *    declares it whatever the level. It is renamed here so
 *    portable/dos.h can declare the Amiga DeleteFile.
 *
 * Close needs no rename for the same reason: WIN32_LEAN_AND_MEAN drops
 * the Win32 Close, so the Amiga name is free. portable/dos.c does not
 * call the Win32 _close at all -- it uses fclose -- so the rename above
 * costs nothing and keeps the three portable headers consistent.
 *
 * GetTempPath is renamed for a future step that needs a temp path;
 * nothing calls it yet. GetMessage is deliberately NOT renamed: nothing
 * in the port collides with it and the message loop is still to come.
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
/* windows.h defines both as __MINGW_NAME_AW(...) already, so these two
 * are deliberate redefinitions and the warning is expected. */
#undef DeleteFile
#undef GetTempPath
#define DeleteFile  AmigaDeleteFile
#define GetTempPath AmigaGetTempPath
/* SetTimer and KillTimer are NOT renamed, though winuser.h declares both
 * (SetTimer(HWND, UINT_PTR, UINT, TIMERPROC) at winuser.h:3044) and
 * WIN32_LEAN_AND_MEAN drops neither. The rename looks right and is not:
 * src/timer.c:36 and :45 define both with no prototype in any header, so
 * renaming reaches the callers but not the definitions, and every caller
 * would want AmigaSetTimer while timer.o exports SetTimer. That is a
 * link failure at step 7, not a warning.
 *
 * The rule instead: a portable .c that needs the Win32 timer must not
 * include windows.h. display.c already does this -- it is the one
 * portable file that calls SetTimer and KillTimer, and it declares the
 * Win32 pair itself. Keep the Win32 timer in display.c and out of every
 * file that includes osapi.h. src/ is hostchecked without windows.h and
 * never sees any of this. */

#endif