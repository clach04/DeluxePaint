/* Portable layer: the Win32 entry point.
 *
 * src/ has no WinMain. Its main() is src/prism.c:267 and it is K&R
 * `main(argc, argv)`, and the CRT calls main(), so this file's WinMain
 * is never reached on its own: this MinGW's WinMainCRTStartup is an
 * alias of the console startup and calls main() regardless of the
 * subsystem. The entry symbol is therefore main, and this file provides
 * it.
 *
 * src/'s main is renamed at link time, in a copy of its object, not in
 * src/:
 *
 *   objcopy --redefine-sym main=SrcMain build/objs/prism.o
 *
 * so the CRT calls this main(), which calls PortableInit with the real
 * HINSTANCE and then SrcMain. src/ is untouched on disk, which is the
 * rule; the rename is a property of the link, not of the source.
 *
 * The HINSTANCE is the one thing src/ cannot supply for itself. Nothing
 * in src/ calls PortableInit -- DPInit goes straight to OpenScreen and
 * OpenWindow (src/dpinit.c:397, :421) -- so without this the class
 * registration in display.c asserts on a NULL instance (display.c:187)
 * before any window exists. src/ cannot pass the instance because it
 * never has one: on the Amiga there is no such thing.
 *
 * src/'s main never returns -- PListen loops until the window closes and
 * then calls exit() -- so the code after SrcMain is only reachable if
 * startup failed.
 *
 * This file must not include portable/osapi.h: winuser.h declares
 * SetTimer and KillTimer and src/timer.c defines both with no prototype.
 * See the note in osapi.h. windows.h is included first and alone. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

/* src/prism.c:267, renamed to SrcMain by objcopy at link time. K&R, no
 * prototype in any header, so declared here and nowhere else. */
int SrcMain(int argc, char **argv);

/* display.c. The only portable function this file needs. */
void PortableInit(void *hInstance);

/* WinMain is kept because the Win32 spec wants it and a future toolchain
 * may call it. It is not the entry on this one; main below is. */
int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show) {
    (void)prev;
    (void)cmd;
    (void)show;
    PortableInit((void *)inst);
    return SrcMain(1, (char **)NULL);
}

/* The entry the CRT actually calls.
 *
 * GetModuleHandle(NULL) is the instance of this executable, which is what
 * WinMain's hinst would have been. It cannot fail: it returns the image
 * base of the running process, and it needs no handle from the caller. */
int main(int argc, char **argv) {
    PortableInit((void *)GetModuleHandle(NULL));
    return SrcMain(argc, argv);
}