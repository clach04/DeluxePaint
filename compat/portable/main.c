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
#include <string.h>
#include <stdlib.h>

/* src/prism.c:267, renamed to SrcMain by objcopy at link time. K&R, no
 * prototype in any header, so declared here and nowhere else. */
int SrcMain(int argc, char **argv);

/* display.c. The only portable function this file needs. */
void PortableInit(void *hInstance);

/* src/prism.c:52,169 -- the startup picture-load trigger and name.
 * SetRGB4-era: DPInit sets these on the Workbench double-click path
 * (argc==0); the CLI picture arg below sets them the same way, before
 * SrcMain, so prism.c's loadAFile block (prism.c:272) fires LoadPic()
 * exactly as it does for a double-clicked project icon. */
extern int loadAFile;
extern unsigned char picname[31];

/* WinMain is kept because the Win32 spec wants it and a future toolchain
 * may call it. It is not the entry on this one; main below is. */
int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show) {
    (void)prev;
    (void)cmd;
    (void)show;
    PortableInit((void *)inst);
    return SrcMain(1, (char **)NULL);
}

/* argv picture loading (hash:1e0dcbf1). DPInit reads argv[1..3] as
 * format (l/m/h), depth (digit), flags (c/o/n). A picture name is
 * the first argument that is none of those: longer than one char,
 * or a single char other than l/m/h or a digit. On a match, chdir
 * to its directory (the Workbench path CurrentDirs there and loads
 * by basename, prism.c LoadPic), copy the basename into picname
 * (31 bytes, so an over-long basename truncates and Open fails with
 * the normal Couldn't Open message), set loadAFile, and REMOVE the
 * argument so DPInit still sees format/depth/flags in their
 * original slots. No match: argv passes through untouched. */
static int IsFormatArg(const char *a) {
    if (a == NULL || a[0] == 0) return 1;
    if (a[1] != 0) return 0;
    if (a[0] == 'l' || a[0] == 'm' || a[0] == 'h') return 1;
    if (a[0] >= '0' && a[0] <= '9') return 1;
    return 0;
}

/* The entry the CRT actually calls.
 *
 * GetModuleHandle(NULL) is the instance of this executable, which is what
 * WinMain's hinst would have been. It cannot fail: it returns the image
 * base of the running process, and it needs no handle from the caller. */
int main(int argc, char **argv) {
    int i, pic = -1;
    PortableInit((void *)GetModuleHandle(NULL));
    for (i = 1; i < argc; i++) {
        if (!IsFormatArg(argv[i])) { pic = i; break; }
    }
    if (pic > 0) {
        char *path = argv[pic];
        char *slash = strrchr(path, '/');
        char *bslash = strrchr(path, '\\');
        char *base = path;
        char dirbuf[1024];
        int j;
        if (slash != NULL || bslash != NULL) {
            char *s = slash;
            size_t dlen;
            if (bslash != NULL && (s == NULL || bslash > s)) s = bslash;
            dlen = (size_t)(s - path);
            if (dlen == 0) dlen = 1;
            if (dlen >= sizeof dirbuf) dlen = sizeof dirbuf - 1;
            memcpy(dirbuf, path, dlen);
            dirbuf[dlen] = 0;
            if (_chdir(dirbuf) != 0)
                fprintf(stderr, "dpaint: cannot chdir to %s\n", dirbuf);
            base = s + 1;
        }
        strncpy((char *)picname, base, sizeof picname - 1);
        picname[sizeof picname - 1] = 0;
        loadAFile = 1;
        /* remove the picture arg; format/depth/flags keep their slots */
        for (j = pic; j + 1 < argc; j++) argv[j] = argv[j + 1];
        argc--;
        fprintf(stderr, "dpaint: loading %s\n", (char *)picname);
        fflush(stderr);
    }
    return SrcMain(argc, argv);
}
