/* Portable layer: plain-name window-function wrappers.
 *
 * display.c defines AmigaCloseWindow/AmigaMoveWindow/AmigaSizeWindow
 * (osapi.h renames them so the Win32 names stay free for windows.h).
 * But src/ objects reference the PLAIN names, and with no plain
 * definition in our objects MinGW auto-import bound them to the
 * Win32 USER32 thunks: CloseWindow(HWND) called with a struct
 * pointer -- a silent no-op, so src/ CloseWindow calls never
 * destroyed any window (measured hash:edfc454c: PaletteTool loop
 * exited, HWND lived). Draw/Text/Open/Read/Write/Close already
 * have plain definitions elsewhere; these three were the gaps.
 *
 * The wrappers cannot live in display.c: windows.h declares
 * CloseWindow/MoveWindow with Win32 prototypes there, conflicting
 * with the Amiga ones (measured build error). This TU therefore
 * includes no windows.h, mirroring the timer precedent in osapi.h:
 * declare the Amiga* definitions locally, define the plain names. */
#include <exec/types.h>
#include "portable/display.h"

void AmigaCloseWindow(struct Window *w);
void AmigaMoveWindow(struct Window *w, WORD x, WORD y);
void AmigaSizeWindow(struct Window *w, WORD dx, WORD dy);

void CloseWindow(struct Window *w) { AmigaCloseWindow(w); }
void MoveWindow(struct Window *w, WORD x, WORD y) { AmigaMoveWindow(w, x, y); }
void SizeWindow(struct Window *w, WORD dx, WORD dy) { AmigaSizeWindow(w, dx, dy); }
