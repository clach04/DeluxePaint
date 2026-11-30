/* Portable layer: the Win32 entry point.
 *
 * -mwindows makes ld look for WinMain, and src/ has no WinMain: its
 * main() is src/prism.c:267 and it is K&R `main(argc, argv)`. So this
 * file is the whole difference between the Amiga source drop and a
 * Windows executable. It is deliberately tiny and it owns nothing: no
 * window, no message loop, no drawing. src/ owns all of that.
 *
 * The one thing it must do that src/ cannot is call PortableInit with
 * the real HINSTANCE. Nothing in src/ calls it -- DPInit goes straight
 * to OpenScreen and OpenWindow (src/dpinit.c:397, :421) -- so without
 * this the class registration in display.c asserts on a NULL instance
 * and fails with 126, which is the failure input_win_test.c:40 records.
 * src/ cannot pass the instance because it never has one: on the Amiga
 * there is no such thing.
 *
 * After that it calls main(argc, argv) and returns its value. src/'s
 * main never returns -- PListen loops until the window closes and then
 * calls exit() -- so the return is only reachable if startup failed.
 *
 * No portable header is included here beyond display.h: this file must
 * not include portable/osapi.h, because winuser.h declares SetTimer and
 * KillTimer and src/timer.c defines both with no prototype. See the
 * note in osapi.h. windows.h is included first and alone. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

/* src/prism.c:267. K&R, no prototype in any header, so declared here
 * and nowhere else. */
int main(int argc, char **argv);

/* display.c. The only portable function this file needs. */
void PortableInit(void *hInstance);

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show) {
    int argc = 1;
    char *argv[2];
    (void)prev;
    (void)cmd;
    (void)show;

    PortableInit((void *)inst);

    /* src/ reads argv[1] to pick a video mode (src/dpinit.c:201) and
     * LoadPic reads it for a file. The Win32 command line is one string,
     * and splitting it is not this file's job: v1 passes no arguments,
     * so argc is 1 and argv[0] is the program name. When a real command
     * line is needed it is parsed here, not in src/. */
    argv[0] = "dpaint";
    argv[1] = NULL;

    return main(argc, argv);
}